#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
: "${GITHUB_WORKSPACE:?}" "${RUNNER_TEMP:?}" "${JUCE_PATH:?}"
cd "$GITHUB_WORKSPACE"
build=$(mktemp -d "$RUNNER_TEMP/sonar-coverage.XXXXXXXX")
evidence="$GITHUB_WORKSPACE/build/sonar-evidence"
mkdir -p "$evidence"
targets=(
    AvrlibHdUnitTests AvrlibHdOscillatorParityTests AvrlibHdModMatrixParityTests
    AvrlibHdOscillatorTests AvrlibHdModMatrixTests SwaraXTTuningFuzzRegressionTests SwaraXTFirmwareParameterTests
    AvrlibHdEnvLfoParityTests SwaraXTIR3109BoardTests SwaraXTDualSvfSection2Tests
    SwaraXTHdSynthesisTests SwaraXTFineFxNumericalTests SwaraXTFineFxIntegrationTests
    SwaraBoardAlgorithmTests SwaraBoardDelayWrapTests SwaraXTStreamingSrcTests
    SwaraXTMidiCc120EmergencySilenceTests SwaraXTPresetStateRestoreTests SwaraXTTuningTableTests
    SwaraXTGuiSyncTests SwaraXTDualSvfGuiTests SwaraXTGuiIndexLayoutTests
    SwaraXTRestoreTransactionTests SwaraXTRestoreCompletionTests SwaraXTStatePublicationTests
    SwaraXTTuningOwnershipTests SwaraXTDirectScalaTests SwaraXTSequenceSnapshotTests
    SwaraXTLiveEngineTests SwaraXTManualFilterSwitchTests SwaraXTDcDormancyTests
    SwaraXTHostStateSafetyTests SwaraXTDefensiveHardeningTests SwaraXTWorkflowTests
    SwaraXTScaleSequencerTests SwaraXTSequencerMidiTests
    AvrlibHdVoiceParityTests AvrlibHdVowelParityTests AvrlibHdSubTransParityTests
    SwaraXTHostGrooveTests SwaraXTArpeggiatorBoundaryTests SwaraXTSequencerTests
    SwaraXTSequencePackExactTests SwaraXTQuantizedCvTests SwaraXTMidiInputTuningTests
    SwaraXTMidiCcNrpnAuthorityTests SwaraXTMidiLifecycleTests SwaraXTPublicationStressTests
    SwaraBoardGuiTests
    SwaraXTPlaybackRegressionTests SwaraXTBooleanParameterTests SwaraXTSequenceNotificationTests
    SwaraXTControlIntegrityTests SwaraXTCurrentStateContractTests SwaraXTFilterQualityOwnershipTests
    SwaraXTDspControlRegressionTests SwaraXTHostSrcExactParityTests SwaraBoardIntegrationTests
)
# Additional modes exercise restore stage rollback and post-render MIDI delivery.
tests=("${targets[@]}"
    SwaraXTRestoreCompletion-listeners SwaraXTRestoreCompletion-preempt
    SwaraXTRestoreCompletion-root SwaraXTRestoreCompletion-allocation
    SwaraXTRestoreCompletion-admission SwaraXTSequencerMidi-post-render
    SwaraXTHostRestoreFault-{decode,tuning,snapshot,parameter,sequence,post,metadata}
    SwaraXTControlIntegrity_{arp,parity,factory-import,upstream,files}
    SwaraXTControlIntegrity_{files-write-failure,files-publish-failure,linkFailure,cleanupFailure,partial-writeFailure}
    SwaraXTStepSourceRegression SwaraXTInputModeRegression SwaraXTMidiOutputLifecycle
)
# Selected tests run multiple threads inside a single CTest process.
coverage_flags="-g1 -O0 --coverage -fprofile-update=atomic"
cmake --preset qual-linux-gcc-debug -B "$build" -DSWARAXT_JUCE_DIR="$JUCE_PATH" \
    -DSWARA_BUILD_STANDALONE=OFF -DSWARA_BUILD_SKIN_EDITOR=OFF \
    -DCMAKE_C_FLAGS_DEBUG="$coverage_flags" -DCMAKE_CXX_FLAGS_DEBUG="$coverage_flags" \
    -DCMAKE_EXE_LINKER_FLAGS=--coverage -DCMAKE_SHARED_LINKER_FLAGS=--coverage
build_started=$SECONDS
cmake --build "$build" --parallel 2 --target "${targets[@]}"
printf 'build_seconds=%s\n' "$((SECONDS - build_started))" > "$evidence/gcc-coverage-phases.txt"
ctest --test-dir "$build" --show-only=json-v1 > "$evidence/registered-ctests.json"
python - "$evidence" "${tests[@]}" <<'PYTHON'
import json
import sys
from pathlib import Path

evidence = Path(sys.argv[1])
names = sys.argv[2:]
tests = json.loads((evidence / "registered-ctests.json").read_text())["tests"]
registered = {test["name"] for test in tests}
if len(set(names)) != len(names) or set(names) - registered:
    sys.exit(f"Duplicate or unregistered coverage tests: {sorted(set(names) - registered)}")
(evidence / "coverage-selection.json").write_text(json.dumps(names, indent=2) + "\n")
PYTHON
# Verify the effective options of the objects built by the selected targets.
python - "$build" <<'PYTHON' | tee "$evidence/gcc-coverage-instrumentation.txt"
from collections import Counter
import json
import re
import subprocess
from pathlib import Path
import shlex
import sys
import os

build = Path(sys.argv[1])
counts = Counter()
external_graphics = re.compile(
    r"Tests/CMakeFiles/SwaraXTSequenceNotificationTests\.dir/(.*/)?sonar-juce/modules/juce_graphics$")
production = Path("Source").resolve()
juce_graphics = Path(os.environ["JUCE_PATH"]).resolve() / "modules/juce_graphics"
excluded_sources = set()
for entry in json.loads((build / "compile_commands.json").read_text()):
    source = Path(entry["file"])
    if source.suffix.lower() not in (".c", ".cc", ".cpp", ".cxx"):
        continue
    args = shlex.split(entry["command"])
    obj = Path(entry["directory"]) / args[args.index("-o") + 1]
    if not obj.is_file():
        continue
    updates = [arg for arg in args if arg.startswith("-fprofile-update=")]
    if "--coverage" not in args or updates[-1:] != ["-fprofile-update=atomic"]:
        sys.exit(f"Missing atomic coverage instrumentation in {obj}")
    if not obj.with_suffix(".gcno").is_file():
        sys.exit(f"Missing coverage notes for {obj}")
    counts["C" if source.suffix == ".c" else "C++"] += 1
    relative = obj.resolve().relative_to(build.resolve())
    if external_graphics.fullmatch(relative.parent.as_posix()):
        if source.resolve().parent != juce_graphics:
            sys.exit(f"Coverage exclusion contains a non-JUCE source: {source}")
        deps = subprocess.check_output(["ninja", "-C", str(build), "-t", "deps", str(relative)], text=True)
        header, *paths = deps.splitlines()
        if "(VALID)" not in header or any(
            (build / path.strip()).resolve().is_relative_to(production)
            for path in paths if path.startswith("    ")
        ):
            sys.exit(f"Coverage exclusion lacks an external-only dependency closure: {obj}")
        excluded_sources.add(source.name)
if "juce_graphics_Harfbuzz.cpp" not in excluded_sources:
    sys.exit("Expected the directly compiled JUCE HarfBuzz coverage object")
print(f"Verified {len(excluded_sources)} external-only sequence-test graphics objects", file=sys.stderr)
if set(counts) != {"C", "C++"}:
    sys.exit(f"Incomplete coverage build: {dict(counts)}")
print(f"Verified --coverage -fprofile-update=atomic in {counts['C']} C and {counts['C++']} C++ object commands")
PYTHON
test_started=$SECONDS
# Check every requested test independently so an absent CTest registration fails.
for test in "${tests[@]}"; do
    ctest --test-dir "$build" --no-tests=error --output-on-failure -R "^${test}$" \
        --output-junit "$evidence/$test.xml"
done
printf 'test_seconds=%s\n' "$((SECONDS - test_started))" >> "$evidence/gcc-coverage-phases.txt"
python - "$build" <<'PYTHON' > "$evidence/gcc-coverage-files.json"
import json
import sys
from pathlib import Path

build = Path(sys.argv[1])
notes = set(build.rglob("*.gcno"))
counters = set(build.rglob("*.gcda"))
if not notes or not counters or any(path.with_suffix(".gcno") not in notes for path in counters):
    sys.exit("Missing notes for GCC coverage counters")
print(json.dumps({"notes": len(notes), "counters": len(counters)}))
PYTHON
python -m venv "$RUNNER_TEMP/sonar-gcovr"
gcovr="$RUNNER_TEMP/sonar-gcovr/bin/gcovr"
"$RUNNER_TEMP/sonar-gcovr/bin/python" -m pip install --disable-pip-version-check gcovr==8.3
"$gcovr" --version | tee "$evidence/gcovr-version.txt"
python -B scripts/ci/test_sonar_coverage_merge.py "$gcovr"
# Keep enough filesystem evidence to distinguish path failures from exhaustion.
{
    df -hP "$GITHUB_WORKSPACE" "$build"
    df -iP "$GITHUB_WORKSPACE" "$build"
} > "$evidence/gcc-coverage-filesystems.txt"
# The oversampled FIR recorded 7,451,964,126 loop checks in the hosted suite.
# Keep gcovr's anomaly check at the next power of two above that count.
aggregation_started=$SECONDS
"$gcovr" --config scripts/ci/sonar-coverage.gcovr.cfg --root "$GITHUB_WORKSPACE" --filter 'Source/' \
    --gcov-executable gcov --gcov-suspicious-hits-threshold "$((1 << 33))" \
    --exclude-unreachable-branches --exclude-throw-branches \
    --sonarqube "$evidence/coverage.xml" --print-summary "$build"
printf 'aggregation_seconds=%s\n' "$((SECONDS - aggregation_started))" >> "$evidence/gcc-coverage-phases.txt"
python - "$evidence/coverage.xml" <<'PY'
from pathlib import Path
import sys
from xml.etree.ElementTree import parse

root = parse(sys.argv[1]).getroot()
assert root.tag == "coverage" and root.attrib["version"] == "1"
files = {entry.attrib["path"]: entry for entry in root.findall("file")}
for name in files:
    if not name.startswith("Source/") or not Path(name).is_file():
        sys.exit(f"Coverage references an untracked or misplaced source path: {name}")
for area in ("Engine/ShruthiPort/", "Engine/DspBoard/", "Plugin/"):
    if not any(path.startswith("Source/" + area) and entry.find("lineToCover[@covered='true']") is not None
               for path, entry in files.items()):
        sys.exit(f"Missing executed production coverage in {area}")
voice = files.get("Source/Engine/ShruthiPort/adapted/shruthi/voice.cc")
if voice is None or voice.find("lineToCover[@covered='true']") is None:
    sys.exit("Missing executed coverage of the production HD voice translation unit")
def probe(path, fragment, *, branches=0):
    source = Path(path).read_text().splitlines()
    line, = (i for i, text in enumerate(source, 1) if fragment in text)
    item = files[path].find(f"lineToCover[@lineNumber='{line}']")
    if item is None or item.get("covered") != "true" or int(item.get("coveredBranches", 0)) < branches:
        sys.exit(f"Missing expected executed coverage: {path}:{line} ({fragment})")
    print(f"{path}:{line} {dict(item.attrib)}")

fir = "Source/Engine/Filter/FilterRateConverter.h"
probe(fir, "result = factor_ == 2 ? decimateFinite<2>", branches=2)
probe(fir, ": decimateFinite<4>")
probe(fir, "std::fegetround() != FE_DOWNWARD", branches=2)
probe(fir, "sum += history[tap + 3] * coefficients[tap + 3]")
tuning = "Source/Engine/SwaraXtEngine.cpp"
probe(tuning, "if (copyTuning && stableTuning_", branches=2)
probe(tuning, "*stableTuning_ = *tuningSlots_[static_cast<size_t>(slot)];")
hd = "Source/Engine/ShruthiPort/include_first/avrlib_hd/research_advanced.h"
probe(hd, "RenderNonlinear(wave, parameter, secondary, tables, increment")
probe(hd, "RenderNative(wave, parameter, tables, increment")
print(f"Generic Coverage XML contains {len(files)} production source paths")
PY
