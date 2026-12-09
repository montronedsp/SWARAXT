# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the distribution archives on their native runners before upload."""
from contextlib import redirect_stdout
import json
import os
import platform
import re
import shutil
import stat
import subprocess
import sys
import tarfile
import time
from pathlib import Path, PurePosixPath
from types import SimpleNamespace
from zipfile import ZipFile

from common import JUCE_SHA, PROJECT_VERSION as VERSION, SOURCE, extract_zip, sha
from desktop import Campaign, verify_binary

PRODUCT = 'Swara XT'
VST3 = Path('VST3/Swara XT.vst3')
MODULE = VST3 / 'Contents/Resources/moduleinfo.json'
SKIN = Path('Skin Examples')


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def verify_members(names):
    paths = [PurePosixPath(name) for name in names]
    require(len(paths) == len(set(paths)), 'Duplicate package member')
    for path, name in zip(paths, names):
        require(path.parts and path.parts[0] == PRODUCT and path.as_posix() == name.rstrip('/')
                and '..' not in path.parts and ':' not in name and '\\' not in name
                and not re.search(r'skin[ _-]*editor', name, re.I), f'Unexpected package member: {name}')


def extract_distribution(archive, destination, windows):
    destination.mkdir()
    if windows:
        with ZipFile(archive) as package:
            members = package.infolist()
            verify_members([member.filename for member in members])
            require(all(not stat.S_ISLNK(member.external_attr >> 16) for member in members),
                    'Unexpected Windows package symlink')
        extract_zip(archive, destination)
    else:
        with tarfile.open(archive, 'r:gz') as package:
            members = package.getmembers()
            verify_members([member.name for member in members])
            require(all(member.isfile() or member.isdir() for member in members),
                    'Unexpected Linux package file type')
            package.extractall(destination, members=members, filter='data')
    return destination / PRODUCT


def verify_layout(root, build, binary, standalone, revision, windows):
    notices = {'README.txt', 'SOURCE.txt', 'LICENSE.txt', 'COPYRIGHT.txt', 'THIRD_PARTY_NOTICES.txt'}
    notices.update(('Documentation/PANEL_ARTWORK_ATTRIBUTION.txt', 'Documentation/CC-BY-SA-3.0.txt',
                    'Documentation/FONT_OFL-1.1.txt') if windows else
                   ('PANEL_ARTWORK_ATTRIBUTION.txt', 'PANEL_ARTWORK_LICENSE.txt', 'FONT_OFL-1.1.txt'))
    skin_files = {SKIN / name for name in ('CC-BY-SA-3.0.txt', 'ATTRIBUTION.md')}
    skin_files.update(SKIN / path.relative_to(SOURCE / 'resources/Skin/Examples')
                      for path in (SOURCE / 'resources/Skin/Examples').rglob('*') if path.is_file())
    skin_files.update(SKIN / 'Decorations' / path.name
                      for path in (SOURCE / 'resources/Skin/Decorations').glob('*.svg'))
    shipped = {path.relative_to(root) for path in root.rglob('*') if path.is_file()}
    expected = {Path(name) for name in notices} | skin_files | {binary, MODULE, standalone}
    require(shipped == expected, f'Package file mismatch: {sorted(shipped ^ expected)}')
    require((root / 'README.txt').read_text(encoding='utf-8').splitlines()[0] == f'{PRODUCT} {VERSION}',
            'Package README version differs')
    provenance = (root / 'SOURCE.txt').read_text(encoding='utf-8').splitlines()
    require(f'Package source revision: {revision}' in provenance
            and f'Package source URL: https://github.com/montronedsp/SWARAXT/tree/{revision}' in provenance,
            'Package source provenance differs')
    module = json.loads(re.sub(r',(\s*[}\]])', r'\1', (root / MODULE).read_text(encoding='utf-8')))
    require(module['Name'] == PRODUCT and module['Version'] == VERSION and module['Classes']
            and all(item['Version'] == VERSION for item in module['Classes']), 'VST3 identity differs')
    for path in (binary, MODULE, standalone):
        require(sha(root / path) == sha(build / 'SwaraXT_artefacts/Release' / path),
                f'Packaged file differs from the production build: {path}')
    return sorted(path.as_posix() for path in shipped)


def windows_version(path):
    result = subprocess.check_output([
        'pwsh', '-NoProfile', '-Command',
        '(Get-Item -LiteralPath $env:SWARA_PACKAGE_BINARY).VersionInfo | ConvertTo-Json -Compress'
    ], env={**os.environ, 'SWARA_PACKAGE_BINARY': str(path)}, text=True, encoding='utf-8')
    version = json.loads(result)
    require(all(version[key] in (VERSION, VERSION + '.0') for key in ('ProductVersion', 'FileVersion')),
            f'Windows binary version differs: {path}')
    return {key: version[key] for key in ('ProductVersion', 'FileVersion')}


def smoke_standalone(campaign, executable, windows):
    if windows:
        command = ['pwsh', '-NoProfile', '-Command',
                   '(Get-Process -Id ([int]$env:SWARA_STANDALONE_PID)).MainWindowTitle']
    else:
        command = ['xwininfo', '-root', '-tree']
    with (campaign.root / 'standalone-launch.log').open('wb') as log, subprocess.Popen(
            [str(executable)], cwd=executable.parent, stdout=log, stderr=subprocess.STDOUT) as process:
        shown = False
        try:
            deadline = time.monotonic() + 30
            while process.poll() is None and time.monotonic() < deadline:
                window = subprocess.check_output(command, text=True, errors='replace', timeout=10,
                    env={**os.environ, 'SWARA_STANDALONE_PID': str(process.pid)})
                if PRODUCT in window:
                    shown = True
                    break
                time.sleep(0.5)
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
        require(shown, 'Packaged Standalone did not start and show its window')


def validate():
    system = platform.system()
    require(system in ('Windows', 'Linux'), 'Native Windows or Linux runner required')
    windows = system == 'Windows'
    build = SOURCE / ('build/win-release' if windows else 'build/linux-release')
    artifacts = SOURCE / f'artifacts/final-{VERSION}'
    validation = Path(os.environ['RUNNER_TEMP']).resolve() / 'swara-package-validation'
    validation.mkdir()
    revision = os.environ['GITHUB_SHA']
    require(re.fullmatch(r'[0-9a-f]{40}', revision) and subprocess.check_output(
        ['git', 'rev-parse', 'HEAD'], cwd=SOURCE, text=True).strip() == revision, 'Checkout identity differs')
    archive_name = (f'SwaraXT-Windows-x64-v{VERSION}.zip' if windows
                    else f'SwaraXT-Linux-x86_64-v{VERSION}.tar.gz')
    archive = artifacts / archive_name
    digest = sha(archive)
    checksums = (artifacts / f'checksums-v{VERSION}.txt').read_text(encoding='ascii').splitlines()
    require([line.lower() for line in checksums if re.fullmatch(r'[0-9a-fA-F]{64}  .+', line)]
            == [f'{digest}  {archive_name.lower()}'], 'Archive checksum differs')
    require(not windows or f'Release source: {revision}' in checksums, 'Checksum source differs')
    extracted = extract_distribution(archive, validation / 'extracted', windows)
    binary = VST3 / ('Contents/x86_64-win/Swara XT.vst3' if windows
                     else 'Contents/x86_64-linux/Swara XT.so')
    standalone = Path('Standalone/Swara XT.exe' if windows else 'Standalone/Swara XT')
    inventory = verify_layout(extracted, build, binary, standalone, revision, windows)
    for path in (binary, standalone):
        verify_binary(extracted / path, system)

    # Recreate the documented manual install in a temporary user directory.
    installed = validation / 'install'
    shutil.copytree(extracted / VST3, installed / VST3)
    shutil.copy2(extracted / standalone, installed)
    exe = installed / standalone.name
    require(sha(installed / binary) == sha(extracted / binary)
            and sha(exe) == sha(extracted / standalone), 'Installed binary differs')

    campaign = Campaign(SimpleNamespace(compiler='msvc' if windows else 'gcc', profile='Release',
                                        root=validation / 'qualification'))
    cache = (build / 'CMakeCache.txt').read_text(encoding='utf-8')
    for option in ('SWARA_BUILD_TESTS:BOOL=OFF', 'SWARA_BUILD_STANDALONE:BOOL=ON', 'SWARA_BUILD_SKIN_EDITOR:BOOL=OFF'):
        require(option in cache.splitlines(), f'Production configuration differs: {option}')
    if not windows:
        require('CMAKE_BUILD_TYPE:STRING=Release' in cache.splitlines(), 'Expected a Linux Release build')
    selected = list((build / 'CMakeFiles').glob('*/CMakeCXXCompiler.cmake'))
    require(len(selected) == 1, 'Missing selected production compiler')
    compiler_config = selected[0].read_text(encoding='utf-8')
    compiler = Path(re.search(r'set\(CMAKE_CXX_COMPILER "([^"]+)"\)', compiler_config)[1])
    compiler_version = re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)', compiler_config)[1]
    compiler_identity = {'version': compiler_version, 'sha256': sha(compiler)}
    if windows:
        versions = {str(path): windows_version(extracted / path) for path in (binary, standalone)}
        for kind, path in (('plugin', installed / binary), ('standalone', exe)):
            campaign.run(f'{kind}-dependencies', ['dumpbin', '/DEPENDENTS', path])
    else:
        defines = build / 'SwaraXT_artefacts/JuceLibraryCode/Release/Defs.txt'
        require(f'JucePlugin_VersionString="{VERSION}"' in defines.read_text(encoding='utf-8')
                and VERSION.encode('ascii') + b'\0' in exe.read_bytes(), 'Standalone version differs')
        versions = {'standalone_binary_version': VERSION, 'generated_version': VERSION}
        for kind, path in (('plugin', installed / binary), ('standalone', exe)):
            campaign.run(f'{kind}-dependencies', ['ldd', path])
            require('not found' not in (campaign.root / f'{kind}-dependencies.log').read_text(),
                    f'Unresolved library dependency for {kind}')
    smoke_standalone(campaign, exe, windows)
    campaign.prepare_validator_source()
    campaign.build_pluginval()
    campaign.build_vst3_validator()
    campaign.validators(installed / VST3)
    pluginval = (campaign.root / 'pluginval.log').read_text(errors='replace')
    require(all(marker in pluginval for marker in ('Num plugins found: 1', 'Strictness level: 10', f'v{VERSION}', 'SUCCESS')),
            'Incomplete pluginval result for the packaged VST3')
    validator = (campaign.root / 'validator-extensive.log').read_text(errors='replace')
    result = re.search(r'Result: (\d+) tests passed, (\d+) tests failed', validator)
    require(result and int(result[1]) >= 100 and int(result[2]) == 0, 'Incomplete Steinberg packaged VST3 validation')
    campaign.report.update(decision='PACKAGED_VALIDATORS_PASS', installation='MANUAL_COPY_AND_REMOVE',
                           standalone=True, distribution='UNSIGNED_RELEASE_ARCHIVE')
    campaign.save()
    shutil.rmtree(installed / VST3)
    exe.unlink()
    require(not any(path.is_file() for path in installed.rglob('*')), 'Uninstall left product files')
    require(sha(archive) == digest, 'Archive changed after validation')
    return {'decision': 'DISTRIBUTION_PASS', 'file': archive_name, 'sha256': digest,
            'size': archive.stat().st_size, 'source': revision, 'run_id': os.environ['GITHUB_RUN_ID'],
            'source_tree': campaign.output(['git', 'rev-parse', 'HEAD:Source'], SOURCE),
            'compiler': compiler_identity, 'juce_sha': JUCE_SHA,
            'standalone_window': True, 'version': VERSION, 'binary_versions': versions,
            'manual_install_and_remove': True, 'skin_editor': False, 'inventory': inventory,
            'validators': campaign.report['external_validators'], 'steinberg_tests_passed': int(result[1])}


def main():
    with redirect_stdout(sys.stderr):
        result = validate()
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
