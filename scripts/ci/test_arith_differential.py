# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import csv
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import arith_differential as arith


class CaptureControls(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def manifest(self, suite, change=None):
        rows = []
        for key, stimulus in arith.scenarios(suite).items():
            row = dict.fromkeys(arith.FIELDS, 0)
            row.update(case=key, name=f'Program, "{key}"', rate=48000)
            row.update(arith.timeline())
            row.update(stimulus)
            rows.append(row)
            for ext in (".state", ".f32"):
                (self.root / (key + ext)).touch()
        if change:
            change(rows)
        with (self.root / "cases.csv").open("w", newline="") as stream:
            writer = csv.DictWriter(stream, arith.FIELDS)
            writer.writeheader()
            writer.writerows(rows)

    def test_inventory_and_boundaries(self):
        self.assertEqual(arith.timeline(), dict(on=48128, off=240128, retrigger=528128,
                                                second_off=552192, samples=792320))
        self.manifest("factory")
        self.assertEqual(len(arith.read_manifest(self.root, "factory")), 57)

    def test_effects(self):
        self.manifest("effects")
        rows = arith.read_manifest(self.root, "effects")
        self.assertEqual(len(rows), 68)
        self.assertEqual((rows["classic-0-127"]["cv1"], rows["classic-0-127"]["cv2"]), ("127", "63"))
        self.assertEqual((rows["dual-16-0"]["cv1"], rows["dual-16-0"]["cv2"]), ("0", "0"))

    def test_invalid_inventory_and_stimulus(self):
        for change in (lambda rows: rows.pop(), lambda rows: rows.append(rows[0]),
                       lambda rows: rows.reverse(), lambda rows: rows[0].update(on=0),
                       lambda rows: rows[-1].update(cv1=0), lambda rows: rows[1].update(cv2=127)):
            with self.subTest(change=change):
                self.manifest("effects", change)
                with self.assertRaises(ValueError):
                    arith.read_manifest(self.root, "effects")

    def test_missing_or_extra_file(self):
        self.manifest("factory")
        path = self.root / "preset-0.state"
        path.rename(self.root / "extra.state")
        with self.assertRaises(ValueError):
            arith.read_manifest(self.root, "factory")

    def test_payload_controls(self):
        a, b = self.root / "a", self.root / "b"
        data = bytes(range(96))
        a.write_bytes(data)
        with patch.object(arith, "CHUNK", 32):
            b.write_bytes(data)
            self.assertNotIn("first_byte", arith.compare_payload(a, b, 96))
            b.write_bytes(data[:52] + b"x" + data[53:])
            self.assertEqual(arith.compare_payload(a, b, 96)["first_byte"], 52)
            b.write_bytes(data[:64])
            self.assertEqual(arith.compare_payload(a, b)["first_byte"], 64)
            with self.assertRaises(ValueError):
                arith.compare_payload(a, b, 96)
            b.write_bytes(b"")
            with self.assertRaises(ValueError):
                arith.compare_payload(a, b)

    def test_paired_capture_and_failure_evidence(self):
        for candidate_drift in (False, True):
            case_root = self.root / str(candidate_drift)
            case_root.mkdir()
            evidence = case_root / "evidence"

            def capture(command, check):
                binary, dest, suite, sustain, release = command
                self.assertTrue(check)
                self.assertEqual((sustain, release), ("4", "6"))
                dest.mkdir()
                # A one-frame fixture exercises the real inventory, comparison and reporting.
                for key in arith.scenarios(suite):
                    drift = binary == "candidate" and key == "dual-16-127" and candidate_drift
                    (dest / (key + ".state")).write_bytes(b"state")
                    (dest / (key + ".f32")).write_bytes(bytes(15) + bytes([int(drift)]))
                previous = self.root
                try:
                    self.root = dest
                    self.manifest(suite)
                finally:
                    self.root = previous

            with patch.object(arith.subprocess, "run", capture), patch.object(
                    arith, "timeline", return_value=dict(on=0, off=0, retrigger=0, second_off=0, samples=1)):
                if candidate_drift:
                    with self.assertRaisesRegex(ValueError, "1 parity differences"):
                        arith.run_pair("baseline", "candidate", case_root, evidence)
                else:
                    arith.run_pair("baseline", "candidate", case_root, evidence)
            report = arith.json.loads((evidence / "comparison.json").read_text())
            self.assertEqual(len(report["cases"]), 125)
            self.assertEqual(report["status"], "FAIL" if candidate_drift else "PASS")
            if candidate_drift:
                row = report["cases"]["effects/dual-16-127"][".f32"]
                self.assertEqual((row["first_frame"], row["field"]), (0, "effect"))
                self.assertEqual(len(list(evidence.rglob("*.f32"))), 2)
            else:
                self.assertEqual(list(evidence.iterdir()), [evidence / "comparison.json"])


if __name__ == "__main__":
    unittest.main()
