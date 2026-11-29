# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the two short, deterministic OutputConditioningCapture suites."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

SUSTAIN = 4
RELEASE = 6
FRAME_BYTES = 16  # pre-blocker, post-blocker, lifecycle flags, effect (four floats)
CHUNK = 1024 * 1024
FIELDS = "case preset name effect cv1 cv2 route mode1 mode2 note velocity rate on off retrigger second_off samples panic".split()


def scenarios(suite):
    if suite == "factory":
        notes = (12, 24, 36, 48, 60, 72, 84, 96)
        velocities = (100, 64, 127, 40, 110, 1, 90, 127)
        return {f"preset-{i}": dict(preset=i, note=notes[i % 8], velocity=velocities[i % 8], route=-1)
                for i in range(57)}
    if suite != "effects":
        raise ValueError(suite)
    # Capture requests 0/127 for both controls. The APVTS ranges are 0..127 and 0..63.
    return {f"{bank}-{effect}-{cv}": dict(preset=0, note=48, velocity=100, route=route,
                                          effect=effect, cv1=cv, cv2=min(cv, 63))
            for bank, route in (("classic", -1), ("dual", 0))
            for effect in range(17) for cv in (0, 127)}


def timeline():
    def frames(milliseconds):
        return ((48 * milliseconds + 255) // 256) * 256

    on = frames(1000)
    off = on + frames(1000 * SUSTAIN)
    retrigger = off + frames(1000 * RELEASE)
    second_off = retrigger + frames(500)
    return dict(on=on, off=off, retrigger=retrigger, second_off=second_off,
                samples=second_off + frames(5000))


def read_manifest(directory, suite):
    expected = scenarios(suite)
    rows = {}
    with (directory / "cases.csv").open(newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream, escapechar="\\")
        if reader.fieldnames != FIELDS:
            raise ValueError(f"{directory}: unexpected column schema")
        for row in reader:
            key = row["case"]
            if key not in expected or key in rows or set(row) != set(FIELDS) or not all(row.values()):
                raise ValueError(f"{directory}: invalid manifest row {row}")
            fixed = dict(rate=48000, panic=0, mode1=0, mode2=0, **timeline(), **expected[key])
            if any(int(row[field]) != value for field, value in fixed.items()):
                raise ValueError(f"{directory}: unexpected stimulus or timeline for {key}: {row}")
            if not (0 <= int(row["effect"]) <= 16 and
                    0 <= int(row["cv1"]) <= 127 and 0 <= int(row["cv2"]) <= 63):
                raise ValueError(f"{directory}: invalid effective controls for {key}")
            rows[key] = row
    if list(rows) != list(expected):
        raise ValueError(f"{directory}: case order or inventory differs from {suite}")
    files = {"cases.csv"} | {key + ext for key in expected for ext in (".state", ".f32")}
    if {path.name for path in directory.iterdir()} != files:
        raise ValueError(f"{directory}: payload inventory differs from {suite}")
    return rows


def compare_payload(left, right, expected_size=None):
    sizes = [p.stat().st_size for p in (left, right)]
    if min(sizes) == 0 or (expected_size is not None and sizes != [expected_size] * 2):
        raise ValueError(f"{left.name}: invalid payload size {sizes}, expected {expected_size}")
    digests = [hashlib.sha256(), hashlib.sha256()]
    offset = 0
    first = None
    with left.open("rb") as a, right.open("rb") as b:
        while True:
            x, y = a.read(CHUNK), b.read(CHUNK)
            if not x and not y:
                break
            if first is None and x != y:
                first = offset + next((i for i, (u, v) in enumerate(zip(x, y)) if u != v),
                                      min(len(x), len(y)))
            digests[0].update(x)
            digests[1].update(y)
            offset += max(len(x), len(y))
    result = {"bytes": sizes[0], "sha256": digests[0].hexdigest()}
    if first is not None:
        result.update(candidate_bytes=sizes[1], candidate_sha256=digests[1].hexdigest(),
                      first_byte=first)
    return result


def save_difference(left, right, dest, first, audio):
    dest.mkdir(parents=True, exist_ok=True)
    # Preserve a complete state or an aligned window around the first audio mismatch.
    start = max(0, first // FRAME_BYTES - 256) * FRAME_BYTES if audio else 0
    for label, path in (("baseline", left), ("candidate", right)):
        with path.open("rb") as stream:
            stream.seek(start)
            excerpt = stream.read(513 * FRAME_BYTES if audio else -1)
        (dest / f"{label}-{path.name}").write_bytes(excerpt)
    return start


def run_pair(baseline, candidate, scratch, evidence):
    evidence.mkdir(parents=True, exist_ok=False)
    report = {"status": "INCOMPLETE", "sustain_seconds": SUSTAIN, "release_seconds": RELEASE,
              "engine_seed": "0x21", "cases": {}, "mismatches": []}
    try:
        for suite in ("factory", "effects"):
            with tempfile.TemporaryDirectory(dir=scratch) as tmp:
                left, right = (Path(tmp) / name for name in ("baseline", "candidate"))
                for binary, dest in ((baseline, left), (candidate, right)):
                    subprocess.run([binary, dest, suite, str(SUSTAIN), str(RELEASE)], check=True)
                before, after = (read_manifest(dest, suite) for dest in (left, right))
                for key, manifest in before.items():
                    label = f"{suite}/{key}"
                    entry = {"manifest": manifest}
                    report["cases"][label] = entry
                    if manifest != after[key]:
                        entry["candidate_manifest"] = after[key]
                        report["mismatches"].append(label + "/manifest")
                    for ext in (".state", ".f32"):
                        name = key + ext
                        audio = ext == ".f32"
                        result = compare_payload(left / name, right / name,
                                                 int(manifest["samples"]) * FRAME_BYTES if audio else None)
                        entry[ext] = result
                        if "first_byte" in result:
                            first = result["first_byte"]
                            result["excerpt_offset"] = save_difference(
                                left / name, right / name, evidence / suite / key, first, audio)
                            if audio:
                                result["first_frame"] = first // FRAME_BYTES
                                result["field"] = ("pre_blocker", "post_blocker", "flags", "effect")[
                                    first % FRAME_BYTES // 4]
                            report["mismatches"].append(label + ext)
        if report["mismatches"]:
            raise ValueError(f"{len(report['mismatches'])} parity differences")
        report["status"] = "PASS"
    except Exception as error:
        report.update(status="FAIL", error=str(error))
        raise
    finally:
        (evidence / "comparison.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("baseline", "candidate", "scratch", "evidence"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    if args.baseline.samefile(args.candidate):
        parser.error("the two captures must come from distinct builds")
    run_pair(args.baseline.resolve(), args.candidate.resolve(), args.scratch, args.evidence)
