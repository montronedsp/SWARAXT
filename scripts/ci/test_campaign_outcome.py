# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check final evidence for qualified, interrupted and contaminated runs."""
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from desktop import Campaign


class CampaignOutcomeTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / 'evidence'
        self.enterContext(patch.dict(os.environ, GITHUB_SHA='a' * 40, GITHUB_RUN_ID='72'))
        self.enterContext(patch('platform.system', return_value='Linux'))

    def campaign(self, profile='Release'):
        job = Campaign(SimpleNamespace(root=self.root, profile=profile, compiler='clang'))
        self.prepare = self.enterContext(patch.object(job, 'prepare', return_value='juce'))
        self.configure = self.enterContext(patch.object(job, 'configure', return_value='build'))
        self.tests = self.enterContext(patch.object(job, 'tests'))
        self.fuzz = self.enterContext(patch.object(job, 'fuzz'))
        self.status = self.enterContext(patch.object(job, 'output', return_value=''))
        return job

    def report(self):
        report = json.loads((self.root / 'report.json').read_text())
        self.assertEqual((report['source_sha'], report['run_id']), ('a' * 40, '72'))
        return report

    def test_fuzz_success_requires_the_fuzz_campaign_and_a_clean_checkout(self):
        job = self.campaign('fuzz')
        self.assertEqual(self.report()['decision'], 'INCOMPLETE')
        job.execute()
        self.fuzz.assert_called_once_with('build')
        self.tests.assert_not_called()
        self.status.assert_called_once()
        self.assertEqual(self.report()['decision'], 'PASS')

    def test_interrupted_regression_records_failure_and_propagates(self):
        job = self.campaign()
        self.tests.side_effect = KeyboardInterrupt('interrupted native suite')
        with self.assertRaises(KeyboardInterrupt):
            job.execute()
        self.fuzz.assert_not_called()
        self.status.assert_not_called()
        self.assertEqual(self.report()['decision'], 'FAIL')
        self.assertEqual(self.report()['failure'], 'interrupted native suite')

    def test_dirty_checkout_invalidates_successful_tests(self):
        job = self.campaign()
        self.status.return_value = ' M Source/Plugin/PluginProcessor.cpp'
        with self.assertRaisesRegex(RuntimeError, 'checkout changed'):
            job.execute()
        self.tests.assert_called_once_with('juce', 'build')
        self.assertEqual(self.report()['decision'], 'FAIL')

    def test_revision_mismatch_precedes_build_or_dependency_changes(self):
        job = Campaign(SimpleNamespace(root=self.root, profile='Debug', compiler='clang'))
        with patch.object(job, 'output', return_value='b' * 40), patch.object(job, 'run') as run:
            with self.assertRaisesRegex(RuntimeError, 'differs from reviewed revision'):
                job.execute()
        run.assert_not_called()
        self.assertEqual(self.report()['decision'], 'FAIL')

    def test_configure_checks_the_effective_cache(self):
        job = Campaign(SimpleNamespace(root=self.root, profile='rtsan', compiler='clang'))
        build = self.root / 'build'
        build.mkdir()
        cache = build / 'CMakeCache.txt'
        cache.write_text('SWARA_BUILD_STANDALONE:BOOL=OFF\nSWARA_BUILD_SKIN_EDITOR:BOOL=ON\n')
        with patch.object(job, 'run') as configure:
            with self.assertRaisesRegex(RuntimeError, 'Unexpected product build mode'):
                job.configure('pinned-juce')
            command = configure.call_args.args[1]
            self.assertIn('-DDIAG_SANITIZER=rtsan', command)
            self.assertIn('-DDIAG_FUZZER=OFF', command)
            self.assertIn('-DSWARAXT_CI_SANITIZER=ON', command)
            self.assertIn('-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', command)
            cache.write_text('SWARA_BUILD_STANDALONE:BOOL=OFF\nSWARA_BUILD_SKIN_EDITOR:BOOL=OFF\n')
            self.assertEqual(job.configure('pinned-juce'), build)

    def test_archived_bundle_matches_its_manifest_and_transport_digest(self):
        job = Campaign(SimpleNamespace(root=self.root, profile='Release', compiler='clang'))
        bundle = self.root.parent / 'fixture.vst3'
        inputs = {'Contents/x86_64-linux/fixture.so': b'fixture module',
                  'Contents/Resources/moduleinfo.json': b'{}'}
        for name, data in inputs.items():
            path = bundle / name
            path.parent.mkdir(parents=True)
            path.write_bytes(data)
        job.report['dependency_overlay'] = {'revision': 'fixture revision'}
        job.package(bundle)
        candidate = job.report['candidate']
        path = self.root / candidate['archive']
        with ZipFile(path) as archive:
            manifest = json.loads(archive.read('provenance.json'))
            self.assertEqual(manifest, candidate['manifest'])
            self.assertEqual(manifest['source_sha'], 'a' * 40)
            self.assertEqual(manifest['dependency_overlay'], job.report['dependency_overlay'])
            cmake = (Path(__file__).resolve().parents[2] / 'CMakeLists.txt').read_text()
            version = re.search(r'project\(SwaraXT VERSION ([0-9.]+) ', cmake).group(1)
            self.assertEqual(manifest['version'], version)
            self.assertTrue(path.name.endswith('-vst3-' + version + '.zip'))
            expected = {bundle.name + '/' + n: hashlib.sha256(data).hexdigest()
                        for n, data in inputs.items()}
            self.assertEqual(manifest['files'], expected)
            for name, digest in expected.items():
                self.assertEqual(hashlib.sha256(archive.read(name)).hexdigest(), digest)
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        self.assertEqual(candidate['sha256'], digest)
        self.assertEqual(path.with_suffix('.sha256').read_text().strip(), digest + '  ' + path.name)
