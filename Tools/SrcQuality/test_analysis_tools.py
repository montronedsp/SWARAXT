# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import csv
import io
import math
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import matplotlib.image
import numpy as np
from scipy.io import wavfile

from Tools.SrcQuality import plots, reference_compare, render_analysis


class SrcAnalysisTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(TemporaryDirectory()))
        self.renders = self.root / 'renders'
        self.native = self.renders / 'native'
        self.native.mkdir(parents=True)
        self.measurements = self.root / 'measurements'
        self.measurements.mkdir()
        self.enterContext(patch.multiple(reference_compare, RENDERS=str(self.native),
                                        MEASUREMENTS=str(self.measurements)))
        self.enterContext(patch.multiple(render_analysis, ROOT=str(self.root), RENDERS=str(self.renders)))
        self.enterContext(patch.multiple(plots, ROOT=str(self.root), MEAS=str(self.measurements),
                                        PLOTS=str(self.root / 'plots')))

    def test_reference_comparison_identifies_external_references_and_error(self):
        rng = np.random.default_rng(51)
        native = rng.normal(0, 0.2, 42000).astype(np.float32)
        native.tofile(self.native / 'native_noise_44100.f32')
        host = reference_compare.reference_soxr(native, 44100).astype(np.float32)
        host.tofile(self.native / 'host_noise_44100_FIR64-P256-lin-A100.f32')
        with redirect_stdout(io.StringIO()):
            reference_compare.main()
        with (self.measurements / 'reference-comparison.csv').open() as stream:
            rows = {row['reference']: row for row in csv.DictReader(stream)}
        self.assertEqual(set(rows), {'soxr-VHQ', 'libsamplerate-sinc_best'})
        for row in rows.values():
            self.assertEqual((row['candidate'], row['source'], row['host_rate']),
                             ('FIR64-P256-lin-A100', 'noise', '44100'))
            self.assertTrue(math.isfinite(float(row['snr_vs_reference_db'])))
        self.assertGreater(float(rows['soxr-VHQ']['snr_vs_reference_db']), 90)
        self.assertGreater(float(rows['libsamplerate-sinc_best']['rms_error']),
                           float(rows['soxr-VHQ']['rms_error']))

    def test_render_reporting_checks_rate_signal_image_and_missing_renders(self):
        rate = 44100
        n = 10000
        tone = 0.5 * np.sin(np.arange(n) * (2 * np.pi * 1000 / render_analysis.NATIVE_RATE))
        wavfile.write(self.native / 'tone_native.wav', round(render_analysis.NATIVE_RATE), tone)
        host = reference_compare.reference_soxr(tone, rate)
        alternate = 0.85 * np.sin(np.arange(len(host)) * (2 * np.pi * 1250 / rate))
        candidate = self.renders / 'fir64'
        candidate.mkdir()
        wavfile.write(candidate / 'tone_44100_fir64.wav', rate, np.column_stack((host, alternate)))
        with redirect_stdout(io.StringIO()):
            render_analysis.main()
        with (self.measurements / 'render-analysis.csv').open() as stream:
            row, = csv.DictReader(stream)
        self.assertEqual((row['case'], row['converter'], row['host_rate']), ('tone', 'fir64', '44100'))
        self.assertAlmostEqual(float(row['fundamental_hz']), 1000, delta=1)
        self.assertAlmostEqual(float(row['rms']), 0.5 / math.sqrt(2), delta=0.01)
        self.assertLess(float(row['image_band_dbc']), -65)
        self.assertGreater(float(row['snr_vs_ref_db']), 80)

    def test_image_analysis_distinguishes_absence_silence_and_high_frequency_energy(self):
        self.assertIsNone(render_analysis.image_band_dbc(np.ones(10000), 39216))
        self.assertIsNone(render_analysis.image_band_dbc(np.ones(16), 96000))
        self.assertIsNone(render_analysis.image_band_dbc(np.zeros(15000), 96000))
        self.assertTrue(np.isnan(render_analysis.fundamental_hz(np.ones(32), 96000)))
        t = np.arange(15000) / 96000
        low = np.sin(2 * np.pi * 1000 * t)
        with_image = low + np.sin(2 * np.pi * 26000 * t)
        self.assertLess(render_analysis.image_band_dbc(low, 96000), -90)
        self.assertAlmostEqual(render_analysis.image_band_dbc(with_image, 96000), -3.01, delta=0.1)

    def test_plot_set_contains_measured_curve_and_impulse(self):
        (self.measurements / 'pure-tone.csv').write_text(
            'candidate,host_rate,tone_hz,passband_err_db,worst_image_dbc\n'
            'FIR64-P256-lin-A100,44100.0,1000,-0.1,-100\n'
            'FIR64-P256-lin-A100,44100.0,10000,-0.2,-95\n'
            'Hermite,96000.0,10000,4,-45\n')
        (self.measurements / 'cpu.csv').write_text(
            'candidate,host_rate,ns_per_output_sample_median\n'
            'FIR64-P256-lin-A100,44100.0,425\nHermite,96000.0,100\n')
        impulse = np.zeros(256, dtype=np.float32)
        impulse[128] = 0.9
        impulse.tofile(self.native / 'host_impulse_44100_FIR64-P256-lin-A100.f32')
        sine = np.sin(np.arange(24500) * 2 * np.pi * 10000 / 44100).astype(np.float32)
        sine.tofile(self.native / 'host_sine10k_44100_FIR64-P256-lin-A100.f32')
        with redirect_stdout(io.StringIO()):
            plots.main()
        files = list((self.root / 'plots').glob('*.png'))
        self.assertEqual({f.stem for f in files}, {'passband', 'images', 'impulse', 'spectrum_10k', 'cpu'})
        for file in files:
            with self.subTest(file=file.name):
                pixels = matplotlib.image.imread(file)
                self.assertGreater(min(pixels.shape[:2]), 400)
                self.assertTrue(np.any(np.ptp(pixels[:, :, :3], axis=2) > 0.4))
