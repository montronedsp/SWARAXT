# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from Tools import audit_shruthi_factory_presets as audit


class FactoryAuditTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        data = self.root / 'third_party/shruthi-1/shruthi/data/factory_data/factory_data.txt'
        data.parent.mkdir(parents=True)
        self.value = bytes(range(92))
        data.write_text('a metadata row\n' + ''.join(f'patch origin{i} {self.value.hex()}\n' for i in range(40)))
        self.header = self.root / 'Source/Plugin/ShruthiFactoryPresetData.h'
        self.header.parent.mkdir(parents=True)
        self.records = [f'{{ "Preset {i}", "Category", "origin{i}", {{' +
                        ', '.join(f'0x{v:02x}' for v in self.value) + '} }' for i in range(40)]
        self.header.write_text('\n'.join(self.records))
        self.enterContext(patch.object(audit, 'ROOT', self.root))
        self.commands = self.enterContext(patch.object(audit.subprocess, 'check_output',
            side_effect=['https://github.com/pichenettes/shruthi-1.git\n', 'a' * 40 + '\n']))

    def test_byte_audit_uses_real_inputs_and_reports_differences(self):
        result = audit.compare()
        self.assertEqual((result['compared'], result['matches']), (40, 40))
        self.assertEqual(result['revision'], 'a' * 40)
        self.assertEqual(self.commands.call_args_list[0].args[0][-3:], ['remote', 'get-url', 'origin'])
        self.commands.side_effect = ['git@github.com:pichenettes/shruthi-1', 'a'*40]
        self.records[12] = self.records[12].replace('0x13', '0xff', 1)
        self.header.write_text('\n'.join(self.records))
        result = audit.compare()
        self.assertEqual(result['matches'], 39)
        self.assertEqual(result['presets'][12]['differences'], [{'byte': 19, 'swara': 255, 'official': 19}])

    def test_refuses_incomplete_or_wrong_length_inputs(self):
        self.header.write_text('\n'.join(self.records[:-1]))
        with self.assertRaisesRegex(ValueError, 'Expected 40'):
            audit.compare()
        self.commands.side_effect = ['https://github.com/pichenettes/shruthi-1', 'a'*40]
        self.records[0] = self.records[0].replace('0x00, ', '')
        self.header.write_text('\n'.join(self.records))
        with self.assertRaisesRegex(ValueError, 'Invalid patch length'):
            audit.compare()

    def test_rejects_unknown_remote_and_checks_output_path(self):
        self.commands.side_effect = ['https://example.invalid/shruthi-1']
        with self.assertRaisesRegex(ValueError, 'Unrecognized upstream'):
            audit.compare()
        with patch.object(audit, 'REPORT_ROOT', self.root):
            self.assertEqual(audit.safe_report_path(Path('ok.json')), self.root / 'ok.json')
            for path in (Path(' '), self.root / 'absolute.json', Path('../outside.json'), Path('wrong.txt')):
                with self.subTest(path=path), self.assertRaises(ValueError):
                    audit.safe_report_path(path)
