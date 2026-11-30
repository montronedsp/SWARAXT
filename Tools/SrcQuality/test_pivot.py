# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from Tools.SrcQuality import pivot


class MeasurementPivotTests(unittest.TestCase):
    def setUp(self):
        home = Path(self.enterContext(TemporaryDirectory()))
        self.root = home / 'measurements'
        self.root.mkdir()
        self.enterContext(patch.object(pivot, 'MEASUREMENTS_ROOT', self.root))
        (home / 'outside.csv').write_text('outside')
        (self.root / 'linked.csv').symlink_to(home / 'outside.csv')
        self.good = self.root / 'measure.csv'
        self.good.write_text('candidate,host_rate,tone_hz,passband_err_db,worst_image_dbc,thdn_dbc\n'
                             'FIR64,48000,1000.0,-0.25,-114,-96\n'
                             'FIR64,96000,1000.0,-3.75,-84,-76\n'
                             'Hermite,48000,5000.0,8.5,-20,-21\n')

    def test_tables_present_actual_metrics_and_missing_cells(self):
        for rates in ([], ['48000']):
            result = StringIO()
            with patch.object(pivot.sys, 'argv', ['pivot.py', 'measure.csv', *rates]), redirect_stdout(result):
                pivot.main()
            text = result.getvalue()
            self.assertIn('PASSBAND ERROR dB', text)
            self.assertIn('-0.25', text)
            self.assertIn('-114.0', text)
            self.assertIn('-96.0', text)
            self.assertIn('        -', text)
            self.assertEqual('-3.75' in text, not rates)

    def test_path_policy_uses_real_measurement_files(self):
        self.assertEqual(pivot.safe_measurement_path('artifacts/src-quality/measurements/measure.csv'), self.good)
        for value, message in [('', 'empty'), (str(self.good), 'relative'), ('../outside.csv', 'contain'),
                               ('measure.txt', 'csv file'), ('missing.csv', 'regular'), ('linked.csv', 'escapes')]:
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, message):
                pivot.safe_measurement_path(value)

    def test_cli_reports_invalid_input_without_opening_a_report(self):
        for argv, error in [(['pivot.py'], 'usage'), (['pivot.py', 'missing.csv'], 'invalid measurement path')]:
            with patch.object(pivot.sys, 'argv', argv), self.assertRaisesRegex(SystemExit, error):
                pivot.main()
