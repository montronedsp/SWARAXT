# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import copy
import json
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from unittest.mock import patch

import desktop


class NativeGateTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.context = {'source_sha': 'a' * 40, 'run_id': '17', 'trusted_root': str(self.root)}
        self.profiles = {}
        self.host = 'PASS: actual plugin two-instance audio/editor/state/reopen lifecycle\nBOOLEAN_NORMALIZATION_PASS\n'
        self.peer = 'DELIBERATE_PREMATURE_PEER_TEARDOWN\nX Error of failed request: BadDrawable\n'
        self.validator = 'Result: 123 tests passed, 0 tests failed\n'
        self.pluginval = f'Num plugins found: 1\nStrictness level: 10\nv{desktop.PROJECT_VERSION}\nSUCCESS\n'
        for compiler, profile in desktop.LINUX_PROFILES:
            directory = self.root / (compiler + '-' + profile)
            directory.mkdir()
            commands = ['harness-tests', 'configure', 'actual-VST3', 'ctest', 'build-regressions',
                        'framework-probes', 'configure-pluginval', 'build-pluginval', 'pluginval-tool-selftest',
                        'pluginval', 'configure-validator', 'build-validator', 'validator-selftest',
                        'validator-extensive']
            data = {'platform': 'Linux', 'source_sha': self.context['source_sha'], 'run_id': '17',
                    'compiler': compiler, 'profile': profile, 'decision': 'PASS', 'test_count': 90,
                    'actual_native_vst3': 'PASS', 'native_reference_negative_control': 'PASS',
                    'native_audio_reference': {'fixture': True}, 'native_audio_reference_manifest_sha256': 'a' * 64,
                    'commands': [{'name': n, 'exit_code': 0} for n in commands] +
                                [{'name': 'peer-teardown-negative-control', 'exit_code': 1}],
                    'peer_teardown_negative_control': 'PASS', 'fuzz_executions': {'state': 12, 'sysex': 24},
                    'sanitizer_negative_controls': 'PASS',
                    'vst3sdk_tool': {'source_sha': desktop.SDK_SHA, 'binary_sha256': 'sdk'},
                    'pluginval_source': {'source_sha': desktop.PLUGINVAL_SHA,
                        'vendor_juce_sha': desktop.PLUGINVAL_JUCE_SHA, 'upstream_fix_sha': desktop.PLUGINVAL_FIX_SHA,
                        'before_sha256': desktop.PLUGINVAL_BEFORE, 'after_sha256': desktop.PLUGINVAL_AFTER,
                        'compiler_portability': desktop.PLUGINVAL_PORTABILITY, 'binary_sha256': 'val'},
                    'external_validators': {'vst3sdk_binary_sha256': 'sdk', 'sha256': 'val'}}
            self.profiles[compiler, profile] = directory, data
            self.write(directory, data)
            (directory / 'ctest.xml').write_text('<testsuites><testsuite>' +
                ''.join(f'<testcase name="case{i}"/>' for i in range(90)) + '</testsuite></testsuites>')
            for name, text in {
                'actual-VST3': self.host, 'framework-probes': 'FRAMEWORK_LOCK_QUEUE_PASS',
                'peer-teardown-negative-control': self.peer, 'pluginval': self.pluginval,
                'validator-extensive': self.validator,
            }.items():
                (directory / (name + '.log')).write_text(text)

    def write(self, directory, report):
        (directory / 'report.json').write_text(json.dumps(report))

    def gate(self):
        output = StringIO()
        # Reference file authentication has its own fixtures. The aggregate
        # test feeds synthetic profile logs to the real gate.
        with patch.object(desktop, 'admit_linux_reference') as reference, redirect_stdout(output):
            desktop.gate('Linux', self.root, self.context)
        return json.loads(output.getvalue()), reference.call_args_list

    def test_gate_requires_every_profile_and_calls_reference_admission(self):
        result, references = self.gate()
        self.assertEqual(result['decision'], 'NATIVE_CI_MATRIX_PASS')
        self.assertEqual(len(result['profiles']), len(desktop.LINUX_PROFILES))
        self.assertEqual(len(references), len(desktop.LINUX_PROFILES) - 1)
        self.assertTrue(all(call.args[-1] == '17' for call in references))
        self.assertFalse(result['distribution_approval'])
        directory, _ = self.profiles['clang', 'fuzz']
        (directory / 'report.json').unlink()
        with self.assertRaisesRegex(RuntimeError, 'Missing or extra native profiles'):
            self.gate()

    def test_mutated_profile_reports_fail_closed(self):
        directory, original = self.profiles['gcc', 'Release']
        revisions = [
            ('source_sha', 'b' * 40, 'mismatched profile provenance'),
            ('decision', 'FAIL', 'Profile did not pass'),
            ('commands', [], 'Missing native setup'),
            ('actual_native_vst3', 'NOT_RUN', 'Missing actual plugin'),
            ('peer_teardown_negative_control', 'NOT_RUN', 'Missing native peer teardown'),
            ('vst3sdk_tool', {'source_sha': 'x'}, 'VST3 SDK validator provenance'),
            ('pluginval_source', {'source_sha': 'x'}, 'corrected pluginval provenance'),
        ]
        for key, value, reason in revisions:
            with self.subTest(key=key), self.assertRaisesRegex(RuntimeError, reason):
                self.write(directory, {**original, key: value})
                self.gate()
        for command, message in [('ctest', 'native command'), ('configure-validator', 'external validator')]:
            changed = copy.deepcopy(original)
            for row in changed['commands']:
                if row['name'] == command:
                    row['exit_code'] = 1
            with self.subTest(command=command), self.assertRaisesRegex(RuntimeError, message):
                self.write(directory, changed)
                self.gate()

    def test_gate_reads_and_checks_actual_logs(self):
        directory, _ = self.profiles['gcc', 'Release']
        cases = [
            ('actual-VST3', self.host, self.host + 'JUCE Assertion failure', 'runtime diagnostic'),
            ('actual-VST3', self.host, self.host.splitlines()[0], 'boolean normalization'),
            ('framework-probes', 'FRAMEWORK_LOCK_QUEUE_PASS', 'incomplete', 'framework lock/queue'),
            ('peer-teardown-negative-control', self.peer, self.peer.replace('BadDrawable', 'other'), 'peer teardown'),
            ('pluginval', self.pluginval, self.pluginval.replace('10', '5'), 'Incomplete pluginval'),
            ('validator-extensive', self.validator, 'Result: 123 tests passed, 1 tests failed', 'Incomplete extensive'),
        ]
        for name, correct, wrong, message in cases:
            with self.subTest(name=name):
                file = directory / (name + '.log')
                file.write_text(wrong)
                with self.assertRaisesRegex(RuntimeError, message):
                    self.gate()
                file.write_text(correct)
        directory, report = self.profiles['clang', 'fuzz']
        self.write(directory, {**report, 'fuzz_executions': {'state': 0, 'sysex': 24}})
        with self.assertRaisesRegex(RuntimeError, 'Missing fuzz execution'):
            self.gate()

    def test_rejects_skipped_and_missing_regression_cases(self):
        directory, report = self.profiles['gcc', 'Release']
        file = directory / 'ctest.xml'
        original = file.read_text()
        file.write_text(original.replace('<testcase name="case1"/>', '<testcase name="case1"><skipped/></testcase>'))
        with self.assertRaisesRegex(RuntimeError, 'Failed, errored or skipped'):
            self.gate()
        file.write_text(original)
        self.write(directory, {**report, 'test_count': 89})
        with self.assertRaisesRegex(RuntimeError, 'Missing native regression'):
            self.gate()


class FocusedHdGateTests(unittest.TestCase):
    def test_exact_focused_report_does_not_satisfy_full_gate(self):
        names = ('SwaraXTHdSynthesisTests', 'SwaraXTGuiSyncTests')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'ctest.xml'

            def write(cases):
                path.write_text('<testsuite>' + cases + '</testsuite>')

            correct = ''.join(f'<testcase name="{name}"/>' for name in names)
            write(correct)
            desktop.validate_hd_ctest(path)
            with self.assertRaisesRegex(RuntimeError, 'Missing native regression'):
                desktop.validate_ctest(path, 2)

            for invalid in (
                correct.replace(names[1], names[0]),
                correct.replace(names[1], 'UnrelatedTest'),
                f'<testcase name="{names[0]}"/>',
            ):
                with self.subTest(report=invalid):
                    write(invalid)
                    with self.assertRaisesRegex(RuntimeError, 'Missing or unexpected HD'):
                        desktop.validate_hd_ctest(path)

            for tag in ('failure', 'error', 'skipped'):
                with self.subTest(tag=tag):
                    write(correct.replace(f'<testcase name="{names[1]}"/>',
                                          f'<testcase name="{names[1]}"><{tag}/></testcase>'))
                    with self.assertRaisesRegex(RuntimeError, 'Failed, errored or skipped HD'):
                        desktop.validate_hd_ctest(path)


class CampaignCommandEvidenceTests(unittest.TestCase):
    def setUp(self):
        from types import SimpleNamespace

        self.root = Path(self.enterContext(tempfile.TemporaryDirectory())) / "campaign"
        self.enterContext(patch.dict('os.environ', GITHUB_SHA='a' * 40, GITHUB_RUN_ID='32'))
        self.campaign = desktop.Campaign(SimpleNamespace(root=self.root, compiler='clang', profile='Release'))

    def test_uses_immutable_validator_binaries_and_reports_real_invocations(self):
        module = self.root / 'test.vst3'
        tools = {'pluginval-build/pluginval': b'first binary', 'validator-build/validator': b'second binary'}
        for path, contents in tools.items():
            file = self.root / path
            file.parent.mkdir()
            file.write_bytes(contents)
        first = self.root / 'pluginval-build/pluginval'
        second = self.root / 'validator-build/validator'
        campaign = self.campaign
        campaign.report['pluginval_source'] = {'binary_sha256': desktop.sha(first)}
        campaign.report['vst3sdk_tool'] = {'binary_sha256': desktop.sha(second)}
        with patch.object(campaign, 'run') as run:
            campaign.validators(module)
            self.assertEqual([c.args[0] for c in run.call_args_list], ['pluginval', 'validator-extensive'])
            self.assertIn('--strictness-level', run.call_args_list[0].args[1])
            self.assertEqual(run.call_args_list[1].args[1], [second, '-e', module])
            self.assertEqual(campaign.report['external_validators']['sha256'], desktop.sha(first))
            for path, reason in [(first, 'pluginval binary changed'), (second, 'validator changed')]:
                original = path.read_bytes()
                path.write_bytes(b'different binary')
                with self.assertRaisesRegex(RuntimeError, reason):
                    campaign.validators(module)
                path.write_bytes(original)

    def test_fuzz_uses_seed_files_and_rejects_unexecuted_inputs(self):
        for i, valid in enumerate((True, False)):
            directory = self.root / str(i)
            directory.mkdir()
            campaign = self.campaign
            campaign.root = directory
            build = directory / 'build'
            build.mkdir()
            for name in ('SwaraXTTuningFuzz', 'SwaraXTStateMidiFuzz'):
                (build / name).touch()

            def run(name, argv, **kwargs):
                if name == 'build-fuzzers':
                    return 0
                self.assertIn('-max_len=4096', argv)
                self.assertEqual(len(list(argv[-1].iterdir())), 4)
                (directory / (name + '.log')).write_text(
                    'stat::number_of_executed_units: 51\n' if valid else 'no input executed')
                return 0

            with patch.object(campaign, 'run', side_effect=run), patch.object(campaign, 'audit'):
                if valid:
                    campaign.fuzz(build)
                    self.assertEqual(campaign.report['fuzz_executions'],
                                     {'SwaraXTTuningFuzz': 51, 'SwaraXTStateMidiFuzz': 51})
                else:
                    with self.assertRaisesRegex(RuntimeError, 'No executed fuzz inputs'):
                        campaign.fuzz(build)

    def test_detects_wrong_binary_architecture_and_build_flags(self):
        path = self.root / 'module'
        elf = bytearray(64)
        elf[:6] = b'\x7fELF\x02\x01'
        elf[18:20] = b'\x3e\x00'
        path.write_bytes(elf)
        desktop.verify_binary(path, 'Linux')
        pe = bytearray(80)
        pe[:2] = b'MZ'
        pe[60:64] = (64).to_bytes(4, 'little')
        pe[64:70] = b'PE\x00\x00\x64\x86'
        path.write_bytes(pe)
        desktop.verify_binary(path, 'Windows')
        with self.assertRaisesRegex(RuntimeError, 'Expected native x86_64 ELF'):
            desktop.verify_binary(path, 'Linux')
        pe[68] = 0
        path.write_bytes(pe)
        with self.assertRaisesRegex(RuntimeError, 'Expected native x86_64 PE'):
            desktop.verify_binary(path, 'Windows')
        rc = {'file': 'resources.rc', 'command': 'rc resources.rc'}
        cpp = lambda command: {'file': 'module.cpp', 'command': command}
        self.assertEqual(desktop.validate_compile_commands([rc, cpp('cl /EHsc /O2 /fsanitize=address')],
                                                          ['/fsanitize=address'], 'Release'), 1)
        for command, flags, config, message in [
            ('cl /Od /DNDEBUG', [], 'Debug', 'disables assertions'),
            ('cl /Od', [], 'Release', 'lacks optimization'),
            ('cl /O2', ['/fsanitize=address'], 'Release', 'Uninstrumented translation unit'),
        ]:
            with self.subTest(command=command), self.assertRaisesRegex(RuntimeError, message):
                desktop.validate_compile_commands([cpp(command)], flags, config)

    def test_preflight_distinguishes_source_submodule_and_dependency_mismatch(self):
        campaign = self.campaign
        root = self.root
        campaign.args.profile = 'Debug'
        (root / 'swara-wm.log').write_text('display started')

        for rejected, reason in [
            ('checkout', 'differs from reviewed revision'),
            ('submodule', 'Submodule revision mismatch'),
            ('dirty', 'Source checkout must be clean'),
            ('juce', 'JUCE revision mismatch'),
            (None, None),
        ]:
            def output(args, cwd=None):
                if args == ['git', 'rev-parse', 'HEAD']:
                    return ('b' if rejected == 'checkout' else 'a') * 40
                if args[:2] == ['git', 'submodule']:
                    return ('+' if rejected == 'submodule' else ' ') + 'e' * 40 + ' dependency'
                if args[:2] == ['git', 'status']:
                    return ' M Source/engine.cc' if rejected == 'dirty' else ''
                self.assertEqual(args[-2:], ['rev-parse', 'HEAD'])
                return 'f' * 40 if rejected == 'juce' else desktop.JUCE_SHA

            with self.subTest(rejected=rejected), patch.object(campaign, 'output', side_effect=output), \
                    patch.object(campaign, 'run') as run, patch('desktop.apply_linux_dependency', return_value=[]), \
                    patch('desktop.architecture', return_value='x86_64'), patch.dict('os.environ', RUNNER_TEMP=str(root)):
                if reason:
                    with self.assertRaisesRegex(RuntimeError, reason):
                        campaign.prepare()
                else:
                    self.assertEqual(campaign.prepare(), root / 'JUCE')
                    self.assertEqual((root / 'display-wm.log').read_text(), 'display started')
                    selected = [call for call in run.call_args_list if call.args[0] == 'dependency-header-preflight']
                    self.assertEqual(len(selected), 1)
                    self.assertIn('-fsyntax-only', selected[0].args[1])
                    self.assertEqual(campaign.report['submodules'], [' ' + 'e' * 40 + ' dependency'])

    def test_failed_sanitizer_sensitivity_control_rejects_build(self):
        campaign = self.campaign
        campaign.args.profile = 'tsan'
        campaign.flags = ['-fsanitize=thread']

        def run(name, argv, **kwargs):
            if name == 'tsan-control-build':
                self.assertIn('-fsanitize=thread', argv)
                return 0
            self.assertIsNone(kwargs['expected'])
            (self.root / (name + '.log')).write_text('ThreadSanitizer: data race')
            return 1

        with patch.object(campaign, 'run', side_effect=run):
            campaign.sanitizer_controls()
        self.assertEqual(campaign.report['sanitizer_negative_controls'], 'PASS')
        with patch.object(campaign, 'run', return_value=0):
            with self.assertRaisesRegex(RuntimeError, 'Sanitizer sensitivity negative control failed'):
                campaign.sanitizer_controls()
