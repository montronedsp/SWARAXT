# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Independently verify expected job evidence for a public macOS run."""
import argparse
import json
import os
from pathlib import Path
import struct
import tempfile

from ci import EXACT, FLAGS, FOCUSED, FORMAT_PATHS, SANITIZER_MARKERS, ctest_results
from pluginval_evidence import pluginval_passed
from policy import (ARCHES, PROFILES, SANITIZER_RUNTIMES, SOURCE, admit, digest, files_manifest, hosted_root,
                    require, safe_extract_tar, verify_actual_host_output)
from reference import verify_capture

MODES = ('preflight', 'build', 'smoke', 'focused', 'full')


def expected_jobs(mode):
    jobs = {'controls': 'success', 'preflight': 'success', 'universal': 'skipped',
            'smoke': 'skipped', 'native': 'skipped'}
    if mode in ('build', 'smoke', 'full'):
        jobs['universal'] = 'success'
    if mode in ('smoke', 'full'):
        jobs['smoke'] = 'success'
    if mode in ('focused', 'full'):
        jobs['native'] = 'success'
    return jobs


def expected_reports(mode):
    result = {('preflight', arch, 'Release') for arch in ARCHES}
    jobs = expected_jobs(mode)
    if jobs['universal'] == 'success':
        result.add(('universal', 'x86_64', 'Release'))
    if jobs['smoke'] == 'success':
        result |= {('smoke', arch, 'Release') for arch in ARCHES}
    if jobs['native'] == 'success':
        result |= {(mode, arch, profile) for arch in ARCHES
                   for profile in (PROFILES if mode == 'full' else ('Release',))}
    return result


def require_fat_arches(executable):
    with executable.open('rb') as binary:
        magic, count = struct.unpack('>II', binary.read(8))
        require(magic in (0xCAFEBABE, 0xCAFEBABF) and count == 2, 'Expected exactly two Mach-O slices')
        fields = '>IIIII' if magic == 0xCAFEBABE else '>IIQQII'
        size = struct.calcsize(fields)
        slices = {}
        for _ in range(count):
            cpu, _, offset, length, *_ = struct.unpack(fields, binary.read(size))
            require(cpu not in slices and length > 0 and offset + length <= executable.stat().st_size,
                    'Invalid Universal slice bounds')
            slices[cpu] = (offset, length)
        require(set(slices) == {0x01000007, 0x0100000C}, 'Universal architecture inventory mismatch')
        intervals = sorted(slices.values())
        require(intervals[0][0] >= 8 + count * size and intervals[0][0] + intervals[0][1] <= intervals[1][0],
                'Overlapping Universal Mach-O slices')
        for cpu, (offset, _) in slices.items():
            binary.seek(offset)
            header_magic, header_cpu = struct.unpack('<II', binary.read(8))
            require(header_magic == 0xFEEDFACF and header_cpu == cpu, 'Mach-O slice header mismatch')


def verify_universal(folder, report):
    archive = folder / 'universal-bundles.tar.gz'
    require(digest(archive) == report['archive_sha256'], 'Universal archive digest mismatch')
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary) / 'candidate'
        safe_extract_tar(archive, root)
        require(set(report['bundles']) == set(report['files']) == set(FORMAT_PATHS), 'Incomplete product manifest')
        for fmt, path in FORMAT_PATHS.items():
            bundle = root / path
            metadata = report['bundles'][fmt]
            require(files_manifest(bundle) == report['files'][fmt], 'Universal file digest mismatch: ' + fmt)
            binary = bundle / 'Contents/MacOS/Swara XT'
            require_fat_arches(binary)
            require(digest(binary) == metadata['executable_sha256']
                    and metadata['version'] == report['source']['version']
                    and metadata['bundle_identifier'] == 'com.MontroneDSP.SwaraXT'
                    and set(metadata['minimum_macos']) == set(ARCHES)
                    and all(value in ('11.0', '11.0.0') for value in metadata['minimum_macos'].values()),
                    'Universal identity mismatch: ' + fmt)


def verify_native(folder, report):
    stage, profile = report['stage'], report['profile']
    inventory = json.loads((folder / 'ctest-inventory.json').read_text())
    all_cases = set(inventory['all'])
    selected = set(FOCUSED) if stage == 'focused' else all_cases
    require(len(all_cases) > 100 and set(FOCUSED) <= all_cases and sorted(selected) == inventory['selected']
            and len(all_cases) == len(inventory['all']), 'Incorrect CTest scope')
    observed = ctest_results(folder / 'ctest.xml')
    require(set(observed) == selected and set(EXACT) <= observed.keys(), 'Native test or public reference evidence missing')
    if profile == 'Release':
        reference = verify_capture(folder / 'classic-first.bin', folder / 'classic-second.bin',
                                   folder / 'public-contract.log')
        require(reference == report['public_reference'], 'Public PCM evidence differs from the native report')
    if profile in FLAGS:
        runtime = SANITIZER_RUNTIMES[profile]
        bundles = report['native_bundles']
        require(report['host_runtime'] == runtime and set(bundles) == set(FORMAT_PATHS)
                and all(bundle['sanitizer_runtime'] == runtime
                        and bundle['architectures'] == [report['architecture']]
                        and bundle['version'] == report['source']['version'] for bundle in bundles.values()),
                'Sanitizer runtime or native bundle identity mismatch')
        instrumentation = json.loads((folder / 'instrumentation.json').read_text())
        paths = {item['path'] for item in instrumentation}
        require(len(instrumentation) == report['compile_audit']['production'] and len(paths) > 10
                and all((SOURCE / path).resolve().is_relative_to(SOURCE / 'Source')
                        and (SOURCE / path).is_file() for path in paths)
                and all(item['flags'] == list(FLAGS[profile]) for item in instrumentation),
                'Native production object instrumentation differs')
        require(report['sanitizer_controls'] == 'PASS'
                and report['compile_audit']['sanitizer_flags'] == list(FLAGS[profile])
                and report['actual_hosts'] == {'AU': 'PASS', 'VST3': 'PASS'},
                'Incomplete native sanitizer evidence')
        controls = ('asan', 'ubsan') if profile == 'asan-ubsan' else ('tsan',)
        for label in controls:
            name = label + '-negative-control'
            require(report['commands'][name]['exit_code'] != 0
                    and SANITIZER_MARKERS[label] in (folder / (name + '.log')).read_text(errors='replace'),
                    'Missing diagnostic sensitivity: ' + label)
        for fmt in ('AU', 'VST3'):
            verify_actual_host_output((folder / ('actual-' + fmt + '.log')).read_text(errors='replace'))


def verify_smoke(folder, report, universal):
    require(report['archive_sha256'] == universal['archive_sha256']
            and report['verified_universal_bundles'] == universal['bundles']
            and report['actual_hosts'] == {'AU': 'PASS', 'VST3': 'PASS'}, 'Smoke checked a different product')
    for fmt in ('AU', 'VST3'):
        verify_actual_host_output((folder / ('actual-' + fmt + '.log')).read_text(errors='replace'))
        require(pluginval_passed(folder, 'pluginval-' + fmt), 'Missing strictness-10 GUI evidence: ' + fmt)
    require('AU VALIDATION SUCCEEDED' in (folder / 'auval.log').read_text(errors='replace'),
            'Missing successful AU validation result')
    for name in ('auval', 'validator-selftest', 'validator-extensive', 'cleanup-owned-au'):
        require(report['commands'][name]['exit_code'] == 0 and (folder / (name + '.log')).is_file(),
                'Missing external validator or cleanup evidence: ' + name)


def evaluate(directory, mode, source_sha):
    directory = hosted_root(directory, SOURCE)
    for job, result in expected_jobs(mode).items():
        require(os.environ.get(job.upper() + '_RESULT') == result, 'Unexpected job outcome: ' + job)
    source = admit(source_sha)
    expected = expected_reports(mode)
    reports = {}
    seen = set()
    for path in directory.glob('*/report.json'):
        require(not path.is_symlink() and not path.parent.is_symlink(), 'Linked evidence is forbidden')
        data = json.loads(path.read_text())
        key = (data['stage'], data['architecture'], data['profile'])
        attempt = int(data['run_attempt'])
        require(key in expected and (key, attempt) not in seen and data['source'] == source
                and data['run_id'] == os.environ['GITHUB_RUN_ID']
                and 0 < attempt <= int(os.environ['GITHUB_RUN_ATTEMPT']), 'Evidence scope, attempt or source mismatch')
        seen.add((key, attempt))
        if key not in reports or attempt > reports[key][0]:
            reports[key] = (attempt, path.parent, data)
    require(set(reports) == expected, 'Missing macOS stage evidence')
    for _, _, report in reports.values():
        require(report['decision'] == 'PASS' and report['toolchain']['xcode'] == ['Xcode 16.4', 'Build version 16F6']
                and report['toolchain']['sdk'] == '15.5' and report['compile_audit']['production'] > 10
                and set(report['compiled_wrappers']) == {'juce_audio_utils.mm', 'juce_audio_processors.mm',
                                                        'juce_audio_basics.mm'},
                'Incomplete native build provenance')
    universal = None
    if mode in ('build', 'smoke', 'full'):
        _, folder, universal = reports[('universal', 'x86_64', 'Release')]
        verify_universal(folder, universal)
    inventories = set()
    for (stage, _, _), (_, folder, data) in reports.items():
        if stage == 'smoke':
            verify_smoke(folder, data, universal)
        if stage in ('focused', 'full'):
            verify_native(folder, data)
            inventories.add(digest(folder / 'ctest-inventory.json'))
    require(len(inventories) <= 1, 'Native CTest inventory differs across architectures or profiles')
    return {'scope': mode, 'source': source, 'run_id': os.environ['GITHUB_RUN_ID'],
            'decision': 'FULL_PASS' if mode == 'full' else 'SCOPED_PASS',
            'reports': [list(key) for key in sorted(reports)]}


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('mode', choices=MODES)
    cli.add_argument('source_sha')
    cli.add_argument('directory', type=Path)
    args = cli.parse_args()
    print(json.dumps(evaluate(args.directory, args.mode, args.source_sha), indent=2))
