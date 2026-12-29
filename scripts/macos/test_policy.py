# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Portable negative controls for macOS qualification input and output."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

from artifact_policy import check_content, check_name
from ci import ctest_results
from package_release_candidate import copy_source_members, source_member_names
from policy import revision, safe_extract_tar, verify_vendor
from processes import run_process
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

    def test_source_tree_rejects_nonportable_paths(self):
        for name in ('/absolute', '../outside', 'nested/../outside', 'nested/.. /outside',
                     'nested//name', 'C:/absolute', 'nested\\name'):
            with self.subTest(name=name), patch(
                'package_release_candidate.subprocess.check_output', return_value=os.fsencode(name) + b'\0'
            ):
                with self.assertRaisesRegex(RuntimeError, 'Unsafe path'):
                    source_member_names(Path('.'), 'a' * 40, 'SwaraXT-source-1.5.1')

    def test_source_archive_only_writes_admitted_paths_and_fresh_headers(self):
        names = {path: f'SwaraXT-source-1.5.1/{path}' for path in ('Tools/a', 'tools/b')}
        with io.BytesIO() as staged, io.BytesIO() as output:
            with tarfile.open(fileobj=staged, mode='w') as stream:
                for path in names:
                    entry = tarfile.TarInfo(path)
                    entry.pax_headers = {'path': path, 'comment': 'discard this input metadata'}
                    entry.mode = 0o4755
                    entry.size = 3
                    stream.addfile(entry, io.BytesIO(b'abc'))
            staged.seek(0)
            with tarfile.open(fileobj=staged) as exported, tarfile.open(fileobj=output, mode='w') as archive:
                copy_source_members(exported, archive, names, set())
            output.seek(0)
            with tarfile.open(fileobj=output) as archive:
                self.assertEqual(archive.getnames(), list(names.values()))
                for entry in archive:
                    self.assertEqual(entry.pax_headers, {})
                    self.assertEqual(entry.mode, 0o755)
                    with archive.extractfile(entry) as content:
                        self.assertEqual(content.read(), b'abc')

    def test_source_archive_rejects_unadmitted_entries_and_links(self):
        names = {'file': 'SwaraXT-source-1.5.1/file'}
        for name, kind, already_written in (('../outside', tarfile.REGTYPE, set()),
                                             ('file', tarfile.SYMTYPE, set()),
                                             ('file', tarfile.LNKTYPE, set()),
                                             ('file', tarfile.REGTYPE, set(names.values()))):
            with self.subTest(name=name, kind=kind), io.BytesIO() as staged, io.BytesIO() as output:
                with tarfile.open(fileobj=staged, mode='w') as stream:
                    entry = tarfile.TarInfo(name)
                    entry.type = kind
                    stream.addfile(entry)
                staged.seek(0)
                with tarfile.open(fileobj=staged) as exported, tarfile.open(fileobj=output, mode='w') as archive:
                    with self.assertRaisesRegex(RuntimeError, 'Unexpected Git archive entry'):
                        copy_source_members(exported, archive, names, already_written)
                    self.assertEqual(archive.getnames(), [])

    def test_supervisor_does_not_accept_a_command_on_its_cli(self):
        script = Path(__file__).with_name('processes.py')
        result = subprocess.run([sys.executable, script, '--supervise', '3', '4', '--', 'unused'],
                                text=True, capture_output=True, timeout=5)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Owned supervisor descriptors required', result.stderr)

    def test_supervisor_preserves_literal_arguments_and_exit_status(self):
        args = ['value with spaces', '--literal', 'value; literal', '']
        with tempfile.TemporaryDirectory() as temporary:
            log = Path(temporary) / 'process.log'
            command = [sys.executable, '-c', 'import json, sys; print(json.dumps(sys.argv[1:])); sys.exit(7)', *args]
            with log.open('w') as stream:
                result = run_process(command, cwd=temporary, env=os.environ.copy(), stdout=stream, timeout=10)
            self.assertEqual(result, 7)
            self.assertTrue(result.cleanup['success'], result.cleanup)
            self.assertEqual(json.loads(log.read_text()), args)

    def test_supervisor_reports_timeout_and_cleans_up_session(self):
        with tempfile.TemporaryDirectory() as temporary:
            log = Path(temporary) / 'timeout.log'
            with log.open('w') as stream:
                result = run_process([sys.executable, '-c', 'import time; time.sleep(20)'],
                                     cwd=temporary, env=os.environ.copy(), stdout=stream, timeout=1)
        self.assertEqual(result, 124)
        self.assertTrue(result.cleanup['timed_out'], result.cleanup)
        self.assertTrue(result.cleanup['success'], result.cleanup)
        self.assertEqual(result.cleanup['remaining'], [])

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
