# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise JUCE preset admission, shipping order and per-preset depth migration."""
import contextlib
import importlib.util
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

tool = Path(__file__).resolve().parents[2] / 'Tools/generate_apvts_factory_presets.py'
spec = importlib.util.spec_from_file_location('apvts_factory_generator', tool)
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class ApvtsFactoryTests(unittest.TestCase):
    bank = [('1996 Sub Bass', 32, 0), ('Ibiza Bass', 48, 0), ('Pong Fun', 54, 24),
            ('Sport Sub', 32, 0), ('Unwanted Truths', 38, 0), ('Vowel drone', 41, 0)]

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.output = self.root / 'result.h'
        self.enterContext(patch.object(generator, 'OUT', self.output))
        self.enterContext(patch.object(sys, 'argv', [str(tool), '--preset-dir', str(self.root)]))
        self.enterContext(contextlib.redirect_stdout(io.StringIO()))

    def preset(self, number, name):
        xml = (f'<STATE presetName="{name}" stateVersion="13"><PARAM id="level" value="0.125"/>'
               '<PARAM id="filter_env_amount" value="81"/><PARAM id="filter_mod_amount" value="82"/>'
               '<PARAM id="filter.shruthi_env" value="83"/><PARAM id="filter.shruthi_lfo" value="84"/></STATE>')
        data = xml.encode('utf-8')
        (self.root / f'{number}.swaraxtpreset').write_bytes(b'VC2!' + struct.pack('<I', len(data)) + data)

    def test_order_and_depth_migration(self):
        for index, (name, _, _) in enumerate(reversed(self.bank)):
            self.preset(index, name)
        self.preset(6, 'CA Voweano')
        self.preset(7, 'Pong Fun_FINALFIX')
        generator.main()
        header = self.output.read_text()
        positions = []
        for index, (name, env, lfo) in enumerate(self.bank):
            positions.append(header.index(f'"{name}",'))
            rows = header.split(f'kUserFactoryParams{index}[] = {{', 1)[1].split('};', 1)[0]
            self.assertEqual([s.strip() for s in rows.splitlines() if s.strip()], [
                '{ "level", 0.125 },', f'{{ "filter.shruthi_env", {env}.0 }},',
                f'{{ "filter.shruthi_lfo", {lfo}.0 }},'])
        self.assertEqual(positions, sorted(positions))
        self.assertIn('kUserFactoryPresetCount = 6;', header)
        self.assertNotIn('Voweano', header)
        self.assertNotIn('FINALFIX', header)

    def test_incomplete_or_duplicate_bank_preserves_previous_output(self):
        self.output.write_bytes(b'previous bank')
        for i, (name, _, _) in enumerate(self.bank[:-1]):
            self.preset(i, name)
        with self.assertRaisesRegex(SystemExit, 'Missing shipping presets.*Vowel drone'):
            generator.main()
        self.assertEqual(self.output.read_bytes(), b'previous bank')
        self.preset(5, self.bank[-1][0])
        self.preset(6, self.bank[0][0])
        with self.assertRaisesRegex(SystemExit, 'Duplicate user factory name'):
            generator.main()
        self.assertEqual(self.output.read_bytes(), b'previous bank')


if __name__ == '__main__':
    unittest.main()
