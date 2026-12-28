# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import tempfile
import unittest
from pathlib import Path

import current_reference as reference
from desktop import admit_linux_reference

SOURCE = Path(__file__).resolve().parents[2]


class LinuxReferenceAdmissionTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.build = self.root / 'build'
        self.build.mkdir()
        self.bindings = {}
        for name in reference.CLASSIC_TESTS:
            executable = self.build / name
            self.bindings[name] = executable
            # Metadata fixture only. Stage checks the ELF signature and x86_64
            # machine identifier. The fixture never executes a test binary.
            executable.write_bytes(b'\x7fELF\x02\x01' + bytes(12) + b'\x3e\0')
        self.revision = reference.subprocess.check_output(
            ['git', '-C', str(SOURCE), 'rev-parse', 'HEAD'], text=True).strip()
        self.identity = reference.context(SOURCE, self.revision, 'gcc-Release', '72')

    def stage(self):
        return reference.stage_reference(self.root, SOURCE, self.identity, self.bindings, self.build)

    def test_stages_all_approved_cases_and_detects_binary_mutation(self):
        manifest = self.stage()
        self.assertEqual(manifest['scope'], 'full-classic-60')
        self.assertEqual(sum(entry['case_count'] for entry in manifest['tests'].values()), 60)
        path = self.root / 'native-reference'
        digest = reference.digest((path / 'manifest.json').read_bytes())
        admit_linux_reference(self.root, manifest, digest, self.revision, 'gcc-Release', '72')
        with self.assertRaisesRegex(RuntimeError, 'Changed current reference producer manifest'):
            admit_linux_reference(self.root, manifest, 'f' * 64, self.revision, 'gcc-Release', '72')
        with self.assertRaisesRegex(RuntimeError, 'new trusted directory'):
            self.stage()
        with self.assertRaisesRegex(RuntimeError, 'Unexpected candidate test command'):
            reference.execute_candidate(path, SOURCE, self.identity, self.build, 'unknown', [])
        name = reference.CLASSIC_TESTS[0]
        with self.assertRaisesRegex(RuntimeError, 'Wrong candidate test executable path'):
            reference.execute_candidate(path, SOURCE, self.identity, self.build, name, [self.root / name])
        self.bindings[name].write_bytes(b'changed')
        with self.assertRaisesRegex(RuntimeError, 'Reference checksum mismatch'):
            reference.admit_reference(path, SOURCE, self.identity, self.build)

    def test_rejects_untrusted_bindings_before_creating_a_manifest(self):
        name = reference.CLASSIC_TESTS[0]
        executable = self.bindings.pop(name)
        with self.assertRaisesRegex(RuntimeError, 'Missing or additional'):
            self.stage()
        self.bindings[name] = self.root / name
        with self.assertRaisesRegex(RuntimeError, 'escaped build root'):
            self.stage()
        self.bindings[name] = self.build / 'wrong'
        with self.assertRaisesRegex(RuntimeError, 'Wrong test executable identity'):
            self.stage()
        self.bindings[name] = executable
        executable.write_bytes(b'MZ not ELF')
        with self.assertRaisesRegex(RuntimeError, 'Expected native x86_64 ELF'):
            self.stage()
        self.assertFalse((self.root / 'native-reference').exists())

    def test_rejects_resealed_changed_cases(self):
        manifest = self.stage()
        directory = self.root / 'native-reference'
        wanted = reference.CLASSIC_TESTS[0]
        path = directory / (wanted + '.json')
        record = reference.decode(path.read_bytes())
        case = next(iter(record['records']))
        record['records'][case][1] = '0' * 16
        altered = reference.encode(record)
        path.write_bytes(altered)
        manifest['tests'][wanted]['record_sha256'] = reference.digest(altered)
        altered_manifest = reference.encode(manifest)
        (directory / 'manifest.json').write_bytes(altered_manifest)
        (directory / 'manifest.sha256').write_text(reference.digest(altered_manifest) + '\n')
        with self.assertRaisesRegex(RuntimeError, 'immutable approved cases'):
            reference.admit_reference(directory, SOURCE, self.identity, self.build)
