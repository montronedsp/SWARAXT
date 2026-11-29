#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise gcovr against real GCC counters from two conditional definitions."""

from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree

CONFIG = Path(__file__).resolve().with_name("sonar-coverage.gcovr.cfg")
SOURCE = """\
#if HD_VOICE
int voice_init(int value) {
    if (value) return 7;
    return 0; /* HD branch with no hits */
}
#else
int voice_init(int value) {
    return value + 5; /* Classic oracle */
}
#endif
int main(void) { return voice_init(1) < 0; }
"""


def check_merge(gcovr, root):
    source = root / "Source/voice.c"
    source.parent.mkdir()
    source.write_text(SOURCE, encoding="utf-8")
    targets = root / "build/Tests/CMakeFiles"

    def compile_and_run(name, hd_voice):
        directory = targets / (name + ".dir")
        directory.mkdir(parents=True)
        subprocess.run(
            ["gcc", "--coverage", "-O0", f"-DHD_VOICE={hd_voice}",
             str(source), "-o", "probe"],
            cwd=directory, check=True,
        )
        subprocess.run([str(directory / "probe")], check=True)
        assert len(list(directory.glob("*.gcno"))) == 1
        assert len(list(directory.glob("*.gcda"))) == 1
        return directory

    hd = compile_and_run("ShippingVoice", 1)
    classic_voice = compile_and_run("AvrlibHdClassicVoiceObj", 0)
    classic_osc = compile_and_run("AvrlibHdClassicOscObj", 0)

    def report(name, path, *flags, expected_error=False):
        xml = root / (name + ".xml")
        result = subprocess.run(
            [gcovr, "--root", str(root), "--filter", "Source/",
             "--gcov-executable", "gcov", "--sonarqube", str(xml), *flags, str(path)],
            cwd=root, capture_output=True, text=True,
        )
        if expected_error:
            assert result.returncode != 0 and "on multiple lines: 2, 7" in result.stderr, result.stderr
            return None
        if result.returncode:
            raise RuntimeError(result.stderr)
        file, = ElementTree.parse(xml).getroot().findall("file")
        assert file.attrib["path"] == source.relative_to(root).as_posix()
        return {int(line.attrib["lineNumber"]): line.attrib for line in file}

    hd_only = report("hd-only", hd)
    assert hd_only[3]["coveredBranches"] == "1" and hd_only[3]["branchesToCover"] == "2"
    assert hd_only[4]["covered"] == "false"
    assert 7 not in hd_only and 8 not in hd_only

    report("strict-mixed", targets, expected_error=True)
    mixed = report("separate-mixed", targets, "--merge-mode-functions", "separate")
    assert all(mixed[n] == data for n, data in hd_only.items())
    assert mixed[8]["covered"] == "true"

    # Verify the exact CI config filters both target directories, including
    # .gcno discovery when a built oracle did not execute.
    assert report("shipping", targets, "--config", str(CONFIG)) == hd_only
    next(classic_osc.glob("*.gcda")).unlink()
    assert report("shipping-with-oracle-notes", targets, "--config", str(CONFIG)) == hd_only

    # A similar name must remain in scope and still trigger strict rejection.
    classic_voice.rename(targets / "AvrlibHdClassicVoiceObjExtra.dir")
    report("unrecognized-variant", targets, "--config", str(CONFIG), expected_error=True)
    print("gcovr merge controls passed: strict rejection, separate union, and shipping-only line/branch parity")


if __name__ == "__main__":
    with TemporaryDirectory(prefix="sonar-coverage-merge-") as tmp:
        check_merge(str(Path(sys.argv[1]).resolve()), Path(tmp))
