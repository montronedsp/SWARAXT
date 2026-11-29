# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check final evidence for qualified, interrupted and contaminated runs."""
import json
import os
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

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
