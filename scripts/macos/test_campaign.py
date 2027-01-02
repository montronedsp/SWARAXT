# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the macOS qualification contract with isolated runner fixtures."""
import argparse
import hashlib
import json
import os
import plistlib
import runpy
import shutil
from pathlib import Path
import struct
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import artifact_policy
import ci
import gate
import login_context
import policy
import package_release_candidate as packaging
from pluginval_evidence import EDITOR_START, EDITOR_FINISH


class Runner(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.env = dict(GITHUB_ACTIONS='true', GITHUB_REPOSITORY=policy.REPOSITORY,
                        SWARAXT_REPOSITORY_PRIVATE='false', RUNNER_ENVIRONMENT='github-hosted',
                        RUNNER_TEMP=str(self.root), GITHUB_RUN_ID='123', GITHUB_RUN_ATTEMPT='1')
        self.enterContext(patch.dict(os.environ, self.env))
        self.sha = policy.git(policy.SOURCE, 'rev-parse', 'HEAD')
        self.identity = dict(source_sha=self.sha, version=policy.product_version())
        self.enterContext(patch('ci.admit', return_value=self.identity))
        self.enterContext(patch('gate.admit', return_value=self.identity))

    def campaign(self, task='focused', profile='Release'):
        args = argparse.Namespace(arch='arm64', root=self.root / task, task=task,
                                  source_sha=self.sha, profile=profile, candidate=self.root)
        with patch('ci.platform.system', return_value='Darwin'), patch('ci.platform.machine', return_value='arm64'), \
                patch('ci.subprocess.run', return_value=argparse.Namespace(stdout='0')):
            return ci.Campaign(args)

    def test_checkout_and_ownership(self):
        self.assertEqual(policy.hosted_root(self.root / 'job'), self.root / 'job')
        with patch('policy.git', return_value=self.sha), self.assertRaisesRegex(RuntimeError, 'clean'):
            policy.admit(self.sha)
        with self.assertRaises(RuntimeError):
            policy.admit('0' * 40)
        for path in (self.root, self.root / '../other', self.root.parent):
            with self.assertRaises(RuntimeError):
                policy.owned_path(path, self.root)
        (self.root / 'alias').symlink_to(self.root)
        with self.assertRaises(RuntimeError):
            policy.owned_path(self.root / 'alias/file', self.root)
        with patch.dict(os.environ, RUNNER_ENVIRONMENT='self-hosted'), self.assertRaises(RuntimeError):
            policy.hosted_root(self.root / 'job')

    def test_upload_and_tool_archives(self):
        archive = self.root / 'tool.zip'
        with zipfile.ZipFile(archive, 'w') as stream:
            binary = zipfile.ZipInfo('app/tool')
            binary.external_attr = 0o100755 << 16
            stream.writestr(binary, b'program')
            stream.writestr('app/info', b'data')
        policy.safe_extract_zip(archive, self.root / 'tool')
        self.assertTrue(os.access(self.root / 'tool/app/tool', os.X_OK))
        with tarfile.open(self.root / 'evidence.tar.gz', 'w:gz') as stream:
            stream.add(archive, arcname='tool.zip')
        with patch.dict(os.environ, SWARA_UPLOAD_PATHS=str(self.root / '*.*')), patch('sys.argv', ['scan']):
            artifact_policy.main()
        with zipfile.ZipFile(archive, 'w') as stream:
            stream.writestr('../outside', b'bad')
        with self.assertRaises(RuntimeError):
            policy.safe_extract_zip(archive, self.root / 'new')
        with self.assertRaises(RuntimeError):
            artifact_policy.scan(self.root / 'missing', self.root)

    def test_login_agent_lifecycle(self):
        (self.root / 'job').mkdir()
        def launch(argv, **kwargs):
            if argv[1] == 'bootstrap':
                folder = Path(argv[-1]).parent
                config = json.loads((folder / 'command.json').read_text())
                self.assertNotIn('UNRELATED', config['environment'])
                login_context.worker(folder)
            return subprocess.CompletedProcess(argv, 0)

        with patch('login_context.subprocess.run', side_effect=launch), \
                patch('login_context.run_process', return_value=login_context.ProcessResult(0, {'success': True})), \
                patch('login_context.signal.signal'):
            result = login_context.run_login(['test'], self.root / 'job/test.log', self.root / 'job',
                                             2, {'UNRELATED': 'x', 'PATH': '/bin'})
        self.assertTrue(result.cleanup['success'])
        self.assertEqual(json.loads((self.root / 'job/owned-login-test/cleanup.json').read_text())['exit_code'], 0)

    def test_local_manifest_and_parser_audit(self):
        scripts = Path(__file__).parent
        output = self.root / 'manifest.json'
        args = ['local_manifest', '--source-sha', self.sha, '--bundles', str(self.root),
                '--output', str(output)]
        with patch.object(sys, 'argv', args), patch('policy.admit', return_value=self.identity), \
                patch('subprocess.run') as seal, patch('ci.bundle_inventory', return_value=({}, {})):
            runpy.run_path(str(scripts / 'local_manifest.py'), run_name='__main__')
        self.assertEqual(seal.call_count, len(ci.FORMAT_PATHS))
        self.assertEqual(json.loads(output.read_text())['source'], self.identity)
        runpy.run_path(str(scripts / 'audit_from_chars.py'))

    def test_dependency_overlay(self):
        import dependency_overlay
        source = self.root / 'source'
        overlay = self.root / 'overlay'
        original = source / dependency_overlay.HEADER
        output = overlay / dependency_overlay.HEADER
        original.parent.mkdir(parents=True)
        output.parent.mkdir(parents=True)
        original.write_bytes(b'    enum ChannelType\r\n')
        expected = b'    enum ChannelType : unsigned int\r\n'
        with patch.object(dependency_overlay, 'BEFORE', policy.digest(original)), \
                patch.object(dependency_overlay, 'AFTER', hashlib.sha256(expected).hexdigest()):
            dependency_overlay.apply(source, overlay)
            dependency_overlay.apply(source, overlay)
        self.assertEqual(output.read_bytes(), expected)
        with self.assertRaises(ValueError):
            dependency_overlay.apply(source, source)

    def test_command_failure_and_report(self):
        job = self.campaign()
        with patch('ci.run_login', return_value=7), self.assertRaisesRegex(RuntimeError, 'Command failed'):
            (job.root / 'probe.log').write_text('failed')
            job.command('probe', ['test'], login=True)
        with patch('ci.run_process', return_value=0):
            job.command('build', ['test'])
        self.assertEqual(json.loads((job.root / 'report.json').read_text())['commands']['probe']['exit_code'], 7)
        with patch.object(job, 'prepare', side_effect=RuntimeError('bad input')), self.assertRaises(RuntimeError):
            job.execute()
        self.assertEqual(job.report['decision'], 'FAIL')

    def test_qa_package_roundtrip(self):
        bundles = self.root / 'bundles'
        files = {}
        for fmt, path in ci.FORMAT_PATHS.items():
            bundle = bundles / path
            bundle.mkdir(parents=True)
            (bundle / 'program').write_bytes(b'fixture')
            files[fmt] = policy.files_manifest(bundle)
        report = self.root / 'report.json'
        report.write_text(json.dumps(dict(source=self.identity, decision='PASS', stage='universal',
                                          files=files, bundles=dict.fromkeys(files, {}))))
        args = argparse.Namespace(source_sha=self.sha, bundles=bundles, report=report,
                                  output=self.root / 'output', juce=self.root / 'juce')
        payload = []
        display_root = []

        def tools(*argv):
            if argv[0] == 'ditto' and '-c' in argv:
                display, archive = argv[-2:]
                display_root.append(display)
                with zipfile.ZipFile(archive, 'w') as stream:
                    for path in display.rglob('*'):
                        stream.write(path, path.relative_to(display.parent))
            elif argv[0] == 'ditto':
                shutil.copytree(display_root[0], argv[-1] / display_root[0].name)
            elif argv[0] == 'pkgbuild':
                argv[-1].write_bytes(b'pkg')
                payload.append(argv[2])
            elif argv[0] == 'pkgutil':
                folder = argv[-1]
                shutil.copytree(payload[0], folder / 'Payload')
                (folder / 'PackageInfo').write_text(
                    f'<pkg-info identifier="com.MontroneDSP.SwaraXT.Plugins.qa.pkg" '
                    f'version="{self.identity["version"]}" install-location="/"/>')

        def metadata(argv, **kwargs):
            if argv[0] == 'codesign':
                return 'Signature=adhoc'
            return '\n'.join(f'{name}\t{mode:o}\t0\t0' for name, (mode, _) in
                             packaging.inventory(payload[0]).items())

        with patch('platform.system', return_value='Darwin'), patch('package_release_candidate.admit',
                return_value=self.identity), patch('package_release_candidate.check_bundle', return_value={}), \
                patch('package_release_candidate.run', side_effect=tools), \
                patch('package_release_candidate.subprocess.check_output', side_effect=metadata), \
                patch('package_release_candidate.source_archive', side_effect=lambda path, *args: path.write_bytes(b'tar')):
            packaging.package(args)
        manifest = json.loads((args.output / 'manifest.json').read_text())
        self.assertEqual(len(manifest['sha256']), 3)
        for name, sha in manifest['sha256'].items():
            self.assertEqual(policy.digest(args.output / name), sha)

    def test_sanitizer_linkage(self):
        resource = self.root / 'clang'
        directory = resource / 'lib/darwin'
        directory.mkdir(parents=True)
        commands = f'cmd LC_RPATH\n cmdsize 96\n path {directory} (offset 12)\n'
        for profile, runtime in policy.SANITIZER_RUNTIMES.items():
            (directory / runtime).touch()
            links = f'binary:\n/usr/lib/libSystem.B.dylib\n@rpath/{runtime} (compatibility version 0.0.0)'
            with self.subTest(profile=profile), patch('policy.subprocess.check_output') as output:
                output.side_effect = [links, str(resource), 'arm64 x86_64']
                self.assertEqual(policy.check_linkage('binary', 'arm64', commands, profile), runtime)
                for other in set(policy.PROFILES) - {profile}:
                    output.side_effect = [links]
                    with self.assertRaises(RuntimeError):
                        policy.check_linkage('binary', 'arm64', commands, other)
                for invalid in ('binary:\n/usr/lib/libSystem.B.dylib', links + '\n@rpath/extra.dylib'):
                    output.side_effect = [invalid]
                    with self.assertRaisesRegex(RuntimeError, 'dependencies'):
                        policy.check_linkage('binary', 'arm64', commands, profile)
                output.side_effect = [links, str(resource)]
                with self.assertRaisesRegex(RuntimeError, 'search path'):
                    policy.check_linkage('binary', 'arm64', commands.replace(str(directory), '/tmp'), profile)
                output.side_effect = [links, str(resource), 'x86_64']
                with self.assertRaisesRegex(RuntimeError, 'does not support'):
                    policy.check_linkage('binary', 'arm64', commands, profile)

    def test_bundle_identity(self):
        for fmt, path in ci.FORMAT_PATHS.items():
            bundle = self.root / path
            contents = bundle / 'Contents'
            (contents / 'MacOS').mkdir(parents=True)
            (contents / 'MacOS/Swara XT').write_bytes(b'fixture')
            info = dict(CFBundleName='Swara XT', CFBundleExecutable='Swara XT',
                        CFBundleIdentifier='com.MontroneDSP.SwaraXT',
                        CFBundleVersion='1.5.2', CFBundleShortVersionString='1.5.2')
            if fmt == 'AU':
                info['AudioComponents'] = [dict(type='aumu', subtype='SwXT', manufacturer='MnTr', version=0x10502)]
            if fmt == 'VST3':
                (contents / 'Resources').mkdir()
                entries = [dict(Category=category, CID=cid, Version='1.5.2')
                           for category, cid in policy.VST3_CLASSES.items()]
                (contents / 'Resources/moduleinfo.json').write_text(json.dumps({'Classes': entries}))
            (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
            with patch('policy.subprocess.check_output', side_effect=[
                'arm64', 'minos 11.0', 'binary:\n/usr/lib/libSystem.B.dylib'
            ]):
                result = policy.check_bundle(bundle, '1.5.2', ('arm64',))
            self.assertEqual(result['minimum_macos'], {'arm64': '11.0'})
            with self.assertRaisesRegex(RuntimeError, 'version'):
                policy.check_bundle(bundle, '1.5.0', ('arm64',))

    def test_preflight(self):
        job = self.campaign('preflight')
        versions = {'xcodebuild': 'Xcode 16.4\nBuild version 16F6', 'sw_vers': '15.5',
                    'cmake': 'cmake version 3.31.6', 'ninja': '1.11.1.git.kitware.jobserver-1'}
        def version(*args):
            if args[0] == 'xcrun':
                return '15.5' if '--show-sdk-version' in args else 'Apple clang version 17.0.0'
            return versions[args[0]]

        def revision(path, *args):
            if args[0] == 'status':
                return ''
            return {'JUCE': policy.JUCE_SHA, 'avrlib': policy.AVRLIB_SHA, 'shruthi-1': policy.SHRUTHI_SHA}[path.name]

        with patch('ci.output', side_effect=version), patch('ci.git', side_effect=revision), \
                patch('ci.installed_version', side_effect=['3.31.6', '1.11.1.4']), \
                patch('ci.platform.python_version_tuple', return_value=('3', '12', '0')), \
                patch.object(job, 'command') as commands, patch.object(job, 'configure') as configure:
            job.execute()
        self.assertEqual(commands.call_count, 3)
        configure.assert_called_once_with(False)
        self.assertEqual(job.report['decision'], 'PASS')

    def test_compile_inventory(self):
        job = self.campaign('full', 'tsan')
        job.juce = self.root / 'JUCE'
        job.build.mkdir()
        sources = list((policy.SOURCE / 'Source').rglob('*.cpp'))[:12]
        sources.extend(job.build / 'generated' / name for name in
                       ('juce_audio_utils.mm', 'juce_audio_processors.mm', 'juce_audio_basics.mm'))
        listing = job.build / 'compile_commands.json'
        commands = [{'file': str(path), 'command': 'clang ' + ' '.join(ci.FLAGS['tsan'])} for path in sources]
        listing.write_text(json.dumps(commands))
        with patch.object(job, 'command'):
            job.configure(True)
            self.assertEqual(job.report['compile_audit']['production'], 12)
            commands[0]['command'] = 'clang'
            listing.write_text(json.dumps(commands))
            with self.assertRaisesRegex(RuntimeError, 'Uninstrumented'):
                job.configure(True)

    def test_sanitizer_controls(self):
        for profile in ci.FLAGS:
            job = self.campaign(profile, profile)
            def command(name, argv, **kwargs):
                if name.endswith('-negative-control'):
                    (job.root / (name + '.log')).write_text(ci.SANITIZER_MARKERS[name.split('-')[0]])
                    return 1
                return 0
            with patch.object(job, 'command', side_effect=command), patch('ci.output'), \
                    patch('ci.check_linkage') as linkage:
                job.sanitizer_controls()
            self.assertEqual(linkage.call_count, 2 if profile == 'asan-ubsan' else 1)
            self.assertEqual(job.report['sanitizer_controls'], 'PASS')

    def test_host_cleanup_and_validators(self):
        job = self.campaign('smoke')
        job.config = 'Release'
        products = job.products()
        au = products / ci.FORMAT_PATHS['AU']
        au.mkdir(parents=True)
        target = self.root / 'installed' / au.name
        target.parent.mkdir()
        def command(name, argv, **kwargs):
            log = job.root / (name + '.log')
            if name == 'reserve-au':
                target.mkdir()
            elif name == 'cleanup-owned-au':
                target.rmdir()
            elif name == 'au-discovery-0':
                log.write_text('AU_DISCOVERY_EXACT_PASS\n')
            elif name.startswith('actual-'):
                log.write_text('Variant D latency: 44100 Hz, 16 samples\nVariant D latency: 48000 Hz, 18 samples\n'
                               'Variant D latency: 96000 Hz, 35 samples\n'
                               'PASS: actual plugin two-instance audio/editor/state/reopen lifecycle\n')
            elif name == 'auval':
                log.write_text('AU VALIDATION SUCCEEDED')
            elif name.startswith('pluginval-'):
                log.write_text((EDITOR_START + '\n' + EDITOR_FINISH + '\n') * 2 + 'SUCCESS\n')
            elif name == 'download-pluginval':
                with zipfile.ZipFile(job.root / 'pluginval.zip', 'w') as stream:
                    stream.writestr('pluginval.app/Contents/MacOS/pluginval', b'fixture')
            return 0

        with patch('ci.AU_PATH', target), patch('ci.check_linkage'), patch('ci.output', return_value='arm64'), \
                patch('ci.git', return_value=ci.SDK_SHA), patch('ci.digest', return_value=ci.PLUGINVAL_SHA), \
                patch.object(job, 'command', side_effect=command):
            job.run_hosts(products, external=True)
        job.report.update(archive_sha256='digest', verified_universal_bundles={})
        for name in ('auval', 'validator-selftest', 'validator-extensive', 'cleanup-owned-au'):
            job.report['commands'][name] = {'exit_code': 0}
            (job.root / (name + '.log')).touch()
        gate.verify_smoke(job.root, job.report, {'archive_sha256': 'digest', 'bundles': {}})
        self.assertFalse(target.exists())
        self.assertEqual(job.report['actual_hosts'], {'AU': 'PASS', 'VST3': 'PASS'})

    def test_universal_archive_and_gate(self):
        job = self.campaign('universal')
        job.config = 'Release'
        products = job.products()
        for path in ci.FORMAT_PATHS.values():
            binary = products / path / 'Contents/MacOS/Swara XT'
            binary.parent.mkdir(parents=True)
            data = struct.pack('>II', 0xcafebabe, 2)
            for cpu, offset in ((0x1000007, 48), (0x100000c, 56)):
                data += struct.pack('>IIIII', cpu, 0, offset, 8, 0)
            for cpu in (0x1000007, 0x100000c):
                data += struct.pack('<II', 0xfeedfacf, cpu)
            binary.write_bytes(data)
        def bundle(path, version, arches, *, profile):
            self.assertEqual(profile, 'Release')
            return dict(version=version, executable_sha256=policy.digest(path / 'Contents/MacOS/Swara XT'),
                        bundle_identifier='com.MontroneDSP.SwaraXT', minimum_macos=dict.fromkeys(arches, '11.0'))
        with patch.object(job, 'configure'), patch.object(job, 'compile'), patch.object(job, 'command'), \
                patch('ci.check_bundle', side_effect=bundle), patch('ci.subprocess.run'), \
                patch('ci.subprocess.check_output', return_value='Signature=adhoc'):
            job.universal()
            job.report['decision'] = 'PASS'
            job.save()
            gate.verify_universal(job.root, job.report)
            smoke = self.campaign('smoke')
            self.assertTrue(smoke.load_universal().is_dir())
        job.report['archive_sha256'] = 'bad'
        with self.assertRaisesRegex(RuntimeError, 'digest'):
            gate.verify_universal(job.root, job.report)

    def test_native_scope_and_capture(self):
        job = self.campaign()
        cases = set(ci.FOCUSED) | {f'case-{i}' for i in range(100)}
        listing = {'tests': [{'name': name, 'properties': []} for name in cases]}
        def command(name, argv, **kwargs):
            if name == 'ctest':
                (job.root / 'ctest.xml').write_text('<testsuite>' + ''.join(
                    f'<testcase name="{case}" status="run"/>' for case in ci.FOCUSED) + '</testsuite>')
            elif name.startswith('classic-'):
                rows = [f'factory-{i}' for i in range(45)]
                rows += [f'rate-block-{r}-{b}' for r in (44100, 48000, 96000) for b in (64, 128, 512)]
                rows += ['sequencer-step', 'state-restore', 'quality-live', 'quality-reprepare']
                rows += [f'{engine}-{quality}-{fx}' for engine in ('hd', 'original')
                         for quality in ('high', 'normal', 'eco') for fx in ('dry', 'fx')]
                rows += [f'row-{i}' for i in range(109 - len(rows))]
                data = b'SWC1'
                for row in rows:
                    data += struct.pack('<I', len(row)) + row.encode() + struct.pack('<diIf', 48000, 128, 1, 0)
                argv[1].write_bytes(data)
            elif name == 'public-contract':
                contract = {'parameters': [{'id': str(i)} for i in range(96)] + [{'id': 'filter_cutoff'}],
                            'factoryPrograms': [{'name': str(i), 'state': 'fixture'} for i in range(45)]}
                (job.root / 'public-contract.log').write_text(json.dumps(contract))
        with patch.object(job, 'configure'), patch.object(job, 'compile'), \
                patch('ci.output', return_value=json.dumps(listing)), patch.object(job, 'command', side_effect=command):
            job.native_tests(True)
        gate.verify_native(job.root, job.report)
        self.assertEqual(job.report['public_reference']['scenarios'], 109)
        (job.root / 'classic-second.bin').write_bytes(b'SWC1')
        with self.assertRaises(RuntimeError):
            gate.verify_native(job.root, job.report)

    def test_sanitized_evidence(self):
        job = self.campaign('full', 'tsan')
        cases = set(ci.FOCUSED) | {f'case-{i}' for i in range(100)}
        inventory = dict(all=sorted(cases), selected=sorted(cases))
        (job.root / 'ctest-inventory.json').write_text(json.dumps(inventory))
        (job.root / 'ctest.xml').write_text('<testsuite>' + ''.join(
            f'<testcase name="{case}" status="run"/>' for case in cases) + '</testsuite>')
        flags = list(ci.FLAGS['tsan'])
        objects = [dict(path=str(path.relative_to(policy.SOURCE)), flags=flags)
                   for path in list((policy.SOURCE / 'Source').rglob('*.cpp'))[:12]]
        listing = job.root / 'instrumentation.json'
        listing.write_text(json.dumps(objects))
        job.report.update(compile_audit=dict(production=12, sanitizer_flags=flags), sanitizer_controls='PASS',
                          actual_hosts={'AU': 'PASS', 'VST3': 'PASS'})
        runtime = policy.SANITIZER_RUNTIMES['tsan']
        job.report['host_runtime'] = runtime
        job.report['native_bundles'] = {
            fmt: dict(sanitizer_runtime=runtime, architectures=['arm64'], version=self.identity['version'])
            for fmt in ci.FORMAT_PATHS
        }
        job.report['commands']['tsan-negative-control'] = dict(exit_code=1)
        (job.root / 'tsan-negative-control.log').write_text(ci.SANITIZER_MARKERS['tsan'])
        for fmt in ('AU', 'VST3'):
            (job.root / ('actual-' + fmt + '.log')).write_text(
                'Variant D latency: 44100 Hz, 16 samples\nVariant D latency: 48000 Hz, 18 samples\n'
                'Variant D latency: 96000 Hz, 35 samples\n'
                'PASS: actual plugin two-instance audio/editor/state/reopen lifecycle\n')
        gate.verify_native(job.root, job.report)
        job.report['host_runtime'] = policy.SANITIZER_RUNTIMES['asan-ubsan']
        with self.assertRaisesRegex(RuntimeError, 'runtime'):
            gate.verify_native(job.root, job.report)
        job.report['host_runtime'] = runtime
        objects[0]['flags'] = []
        listing.write_text(json.dumps(objects))
        with self.assertRaisesRegex(RuntimeError, 'instrumentation'):
            gate.verify_native(job.root, job.report)

    def test_gate_requires_both_architectures(self):
        directory = self.root / 'reports'
        for name, result in gate.expected_jobs('preflight').items():
            os.environ[name.upper() + '_RESULT'] = result
        for arch in policy.ARCHES:
            folder = directory / arch
            folder.mkdir(parents=True)
            report = dict(stage='preflight', architecture=arch, profile='Release', source=self.identity,
                          run_id='123', run_attempt='1', decision='PASS',
                          toolchain={'xcode': ['Xcode 16.4', 'Build version 16F6'], 'sdk': '15.5'},
                          compile_audit={'production': 20},
                          compiled_wrappers=['juce_audio_utils.mm', 'juce_audio_processors.mm', 'juce_audio_basics.mm'])
            (folder / 'report.json').write_text(json.dumps(report))
        self.assertEqual(gate.evaluate(directory, 'preflight', self.sha)['decision'], 'SCOPED_PASS')
        (folder / 'report.json').unlink()
        with self.assertRaisesRegex(RuntimeError, 'Missing macOS'):
            gate.evaluate(directory, 'preflight', self.sha)
        self.assertEqual(len(gate.expected_reports('full')), 13)
        with patch.dict(os.environ, NATIVE_RESULT='failure'), self.assertRaisesRegex(RuntimeError, 'outcome'):
            gate.evaluate(directory, 'preflight', self.sha)
