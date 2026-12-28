# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Portable negative controls for macOS qualification input and output."""
import io
from pathlib import Path
import tarfile
import tempfile
import unittest

from artifact_policy import check_content, check_name
from ci import ctest_results
from policy import revision, safe_extract_tar, verify_vendor
from reference import read_matrix


class PolicyTests(unittest.TestCase):
    def test_exact_hash_and_vendor_pin(self):
        self.assertEqual(revision('a' * 40), 'a' * 40)
        for incorrect in ('main', 'a' * 39, 'z' * 40):
            with self.assertRaises(RuntimeError):
                revision(incorrect)
        verify_vendor()

    def test_archive_rejects_escape_links_and_duplicates(self):
        for kind in ('escape', 'link', 'duplicate'):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                archive = root / 'archive.tar.gz'
                with tarfile.open(archive, 'w:gz') as stream:
                    member = tarfile.TarInfo('AU/../outside' if kind == 'escape' else 'AU/inside')
                    if kind == 'link':
                        member.type = tarfile.SYMTYPE
                        member.linkname = 'outside'
                    stream.addfile(member)
                    if kind == 'duplicate':
                        stream.addfile(member)
                with self.assertRaises(RuntimeError):
                    safe_extract_tar(archive, root / 'extract')

    def test_upload_rejects_credential_material(self):
        with self.assertRaises(RuntimeError):
            check_name('output/AuthKey_TEST.p8')
        with self.assertRaises(RuntimeError):
            check_content(io.BytesIO(b'-----BEGIN ' + b'PRIVATE KEY-----'))
        check_content(io.BytesIO(b'public qualification result'))

    def test_gate_requires_passing_ctest(self):
        with tempfile.TemporaryDirectory() as temporary:
            junit = Path(temporary) / 'ctest.xml'
            junit.write_text('<testsuite><testcase name="case" status="run"/></testsuite>')
            self.assertEqual(ctest_results(junit), {'case': 'PASS'})
            for failure in ('skipped', 'failure', 'error'):
                junit.write_text(f'<testsuite><testcase name="case" status="run"><{failure}/></testcase></testsuite>')
                with self.assertRaises(RuntimeError):
                    ctest_results(junit)

    def test_incomplete_classic_matrix_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            capture = Path(temporary) / 'capture.bin'
            capture.write_bytes(b'SWC1')
            with self.assertRaisesRegex(RuntimeError, 'Incomplete Classic'):
                read_matrix(capture)


if __name__ == '__main__':
    unittest.main()
