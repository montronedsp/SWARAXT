# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect native audio review evidence without staging or sealing a reference."""

import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess

from common import JUCE_SHA, SOURCE, architecture, command_argv, msvc_environment, sha
import current_reference
from linux_dependency import apply as verify_linux_juce
import windows_current_reference
from windows_toolchain_identity import verify_identity

REVIEWED = '5e40b12c845ff13910ca9ff3d122a6706a1840ab'
AUTHORITY = '5114540eef538453aea10a7162d5543c894a9835'
TESTS = windows_current_reference.ALL_TESTS
HEADER = 'Source/Engine/SwaraXtEngine.h'
SWITCHES = (
    b'FirmwareLifecycle firmwareLifecycle_ = FirmwareLifecycle::optimized;',
    b'static bool continuousFirmware() noexcept { return true; }',
    b'static bool optimizeSilentState() noexcept { return true; }',
)


def capture_records(log, expected_cases):
    records = {}
    for line in log.splitlines():
        match = re.fullmatch(r'GOLDEN (?:classic|integrated|src) (.+) samples=(\d+) hash=([0-9a-f]{16})', line)
        if match:
            name, samples, fingerprint = match[1], int(match[2]), match[3]
        elif line.startswith('DUAL_SVF_HEADLESS '):
            row = json.loads(line.removeprefix('DUAL_SVF_HEADLESS '))
            name, samples, fingerprint = row['case'], row['samples'], row['hash']
        else:
            continue
        if name in records or not re.fullmatch('[0-9a-f]{16}', fingerprint):
            raise RuntimeError(f'Invalid or repeated record: {name}')
        records[name] = [samples, fingerprint]
    if {name: row[0] for name, row in records.items()} != {
            name: row[0] for name, row in expected_cases.items()}:
        raise RuntimeError('Capture did not produce the authenticated case inventory and sample counts')
    return records


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + '\n', encoding='utf-8')


def run(args):
    system = platform.system()
    if architecture() != 'x86_64' or {'msvc': 'Windows', 'gcc': 'Linux', 'clang': 'Linux'}[args.compiler] != system:
        raise RuntimeError('Expected native x86_64 capture platform')
    root = args.root.resolve()
    root.mkdir(parents=True, exist_ok=False)
    evidence = root / 'evidence'
    evidence.mkdir()
    env = os.environ.copy()
    frontends = {name: shutil.which(name) for name in ('cmake', 'ninja')}
    if any(path is None for path in frontends.values()):
        raise RuntimeError('Pinned CMake/Ninja missing')
    if system == 'Windows':
        env = msvc_environment(env, root)
    cc, cxx = {'msvc': ('cl', 'cl'), 'gcc': ('gcc', 'g++'), 'clang': ('clang-21', 'clang++-21')}[args.compiler]
    compiler = Path(shutil.which(cxx, path=env['PATH'])).resolve()
    identity = {'use': 'diagnostic evidence only', 'platform': system, 'compiler': str(compiler),
                'compiler_sha256': sha(compiler), 'source_sha': REVIEWED, 'authority_sha': AUTHORITY,
                'workflow_sha': env.get('GITHUB_SHA'), 'run_id': env.get('GITHUB_RUN_ID'),
                'runner_image': env.get('ImageVersion'), 'juce_sha': JUCE_SHA, 'frontends': frontends,
                'commands': {}, 'captures': {}}

    def command(name, argv, cwd=SOURCE, run_env=None, allow_failure=False):
        actual_env = env if run_env is None else run_env
        argv = command_argv([frontends.get(str(argv[0]), argv[0]), *argv[1:]], actual_env)
        path = evidence / (name + '.log')
        with path.open('w', encoding='utf-8') as stream:
            result = subprocess.run(argv, cwd=cwd, env=actual_env, stdout=stream, stderr=subprocess.STDOUT,
                                    timeout=100 * 60, check=False)
        identity['commands'][name] = {'argv': argv, 'exit': result.returncode}
        write_json(evidence / 'capture.json', identity)
        text = path.read_text(encoding='utf-8', errors='replace')
        print(f'{name}: exit {result.returncode}', flush=True)
        if result.returncode and not allow_failure:
            raise RuntimeError(f'{name} failed: {text[-4000:]}')
        return result.returncode, text

    _, version = command('compiler-version', [compiler, '/Bv' if system == 'Windows' else '--version'],
                         allow_failure=system == 'Windows')
    if system == 'Windows':
        verify_identity(compiler, version, identity['compiler_sha256'])

    policy = windows_current_reference if system == 'Windows' else current_reference
    package = SOURCE / policy.PACKAGE_FILE
    if sha(package) != policy.PACKAGE_SHA256:
        raise RuntimeError('Unexpected historical package bytes')
    sealed = json.loads(package.read_bytes())['tests']

    juce = root / 'JUCE'
    command('fetch-juce', ['git', '-c', 'core.autocrlf=false', 'clone', '--filter=blob:none', '--no-checkout',
                           'https://github.com/juce-framework/JUCE.git', juce])
    command('checkout-juce', ['git', '-C', juce, 'checkout', '--detach', JUCE_SHA])
    if system == 'Linux':
        verify_linux_juce(juce, root)

    authority = root / 'old'
    reviewed = root / 'src'
    for name, path, revision in (('authority', authority, AUTHORITY), ('reviewed', reviewed, REVIEWED)):
        command(f'checkout-{name}', ['git', '-c', 'core.autocrlf=false', 'worktree', 'add', '--detach', path, revision])
        command(f'submodules-{name}', ['git', '-c', 'url.https://github.com/.insteadOf=git://github.com/',
                                        'submodule', 'update', '--init', '--recursive'], cwd=path)
        _, submodules = command(f'submodule-status-{name}', ['git', 'submodule', 'status', '--recursive'], cwd=path)
        if any(not entry.startswith(' ') for entry in submodules.splitlines()):
            raise RuntimeError('Unpinned submodule checkout')

    header = reviewed / HEADER
    production = header.read_bytes()
    if any(production.count(pattern) != 1 for pattern in SWITCHES):
        raise RuntimeError('Unexpected production lifecycle selection')

    for label, path, converter, lifecycle in (
            ('authority', authority, None, None), ('A', reviewed, 'A', 'legacy'),
            ('B', reviewed, 'D', 'legacy'), ('C', reviewed, 'D', 'continuous'), ('D', reviewed, 'D', 'optimized')):
        if path == reviewed:
            modes = (lifecycle != 'legacy', lifecycle == 'optimized')
            modified = production.replace(SWITCHES[0], SWITCHES[0].replace(b'optimized', lifecycle.encode()))
            for pattern, mode in zip(SWITCHES[1:], modes):
                if not mode:
                    modified = modified.replace(pattern, pattern.replace(b'true', b'false'))
            header.write_bytes(modified)

        _, source_id = command(f'source-{label}', ['git', 'rev-parse', 'HEAD', 'HEAD^{tree}'], cwd=path)
        _, overlay = command(f'lifecycle-selector-{label}', ['git', 'diff', '--', HEADER], cwd=path)
        if label in ('D', 'authority') and overlay:
            raise RuntimeError(f'The {label} capture must use unmodified source')
        build = root / ('old-build' if path == authority else 'build')
        options = [f'-DCMAKE_C_COMPILER={cc}', f'-DCMAKE_CXX_COMPILER={cxx}',
                   f'-DCMAKE_MAKE_PROGRAM:FILEPATH={frontends["ninja"]}', f'-DSWARAXT_JUCE_DIR={juce}',
                   f'-DCMAKE_PROJECT_INCLUDE={path / "scripts/ci/project.cmake"}',
                   '-DCMAKE_BUILD_TYPE=Release', '-DSWARA_BUILD_TESTS=ON', '-DSWARA_BUILD_STANDALONE=OFF',
                   '-DSWARA_BUILD_SKIN_EDITOR=OFF', '-DSWARAXT_SHARE_TEST_JUCE=ON',
                   '-DSWARAXT_SHARE_TEST_PRODUCTION=ON', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']
        if converter:
            options.append(f'-DSWARA_RATE_RESEARCH_VARIANT={converter}')
        if args.compiler == 'clang':
            options.extend(('-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld-21',
                            '-DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld-21',
                            '-DCMAKE_MODULE_LINKER_FLAGS=-fuse-ld=lld-21'))
        command(f'configure-{label}', ['cmake', '-S', path, '-B', build, '-G', 'Ninja', *options])
        command(f'build-{label}', ['cmake', '--build', build, '--parallel', '4', '--target', *TESTS])
        shutil.copyfile(build / 'compile_commands.json', evidence / f'compile-{label}.json')
        captures = {}
        identity['captures'][label] = {'source': source_id.splitlines(), 'converter': converter,
                                       'lifecycle': lifecycle, 'captures': captures}
        for test in TESTS:
            executables = list((build / 'Tests').rglob(test + ('.exe' if system == 'Windows' else '')))
            if len(executables) != 1:
                raise RuntimeError(f'Expected exactly one executable: {test}')
            executable = executables[0]
            raw = evidence / label / test
            raw.mkdir(parents=True)
            result, log = command(f'{label}-{test}', [executable], cwd=raw,
                                  run_env={**env, 'SWARA_CURRENT_REFERENCE_DIR': str(raw)},
                                  allow_failure=True)
            if result not in (0, 1):
                raise RuntimeError(f'{label} {test} did not run normally')
            captured = capture_records(log, sealed[test]['cases'])
            captures[test] = {'exit': result, 'executable_sha256': sha(executable), 'records': captured,
                              'files': {p.relative_to(raw).as_posix(): sha(p) for p in raw.rglob('*') if p.is_file()}}
        write_json(evidence / 'capture.json', identity)

    ledger = []
    for test in TESTS:
        for case, expected in sealed[test]['cases'].items():
            values = {label: item['captures'][test]['records'][case] for label, item in identity['captures'].items()}
            ledger.append({'test': test, 'case': case, 'sealed': expected, **values})
    write_json(evidence / 'comparison.json', ledger)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--compiler', choices=('msvc', 'gcc', 'clang'), required=True)
    run(parser.parse_args())
