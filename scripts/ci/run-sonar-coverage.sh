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
    AvrlibHdEnvLfoParityTests SwaraXTIR3109BoardTests SwaraXTDualSvfSection2Tests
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
cmake --build "$build" --parallel 2 --target "${targets[@]}"
# Verify the effective options of the objects built by the selected targets.
python - "$build" <<'PYTHON' | tee "$evidence/gcc-coverage-instrumentation.txt"
from collections import Counter
import json
from pathlib import Path
import shlex
import sys

build = Path(sys.argv[1])
counts = Counter()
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
if set(counts) != {"C", "C++"}:
    sys.exit(f"Incomplete coverage build: {dict(counts)}")
print(f"Verified --coverage -fprofile-update=atomic in {counts['C']} C and {counts['C++']} C++ object commands")
PYTHON
# Check every requested test independently so an absent CTest registration fails.
for test in "${tests[@]}"; do
    ctest --test-dir "$build" --no-tests=error --output-on-failure -R "^${test}$" \
        --output-junit "$evidence/$test.xml"
done
python -m venv "$RUNNER_TEMP/sonar-gcovr"
gcovr="$RUNNER_TEMP/sonar-gcovr/bin/gcovr"
"$RUNNER_TEMP/sonar-gcovr/bin/python" -m pip install --disable-pip-version-check gcovr==8.3
"$gcovr" --version
python -B scripts/ci/test_sonar_coverage_merge.py "$gcovr"
# The oversampled FIR recorded 7,451,964,126 loop checks in the hosted suite.
# Keep gcovr's anomaly check at the next power of two above that count.
"$gcovr" --config scripts/ci/sonar-coverage.gcovr.cfg --root "$GITHUB_WORKSPACE" --filter 'Source/' \
    --gcov-executable gcov --gcov-suspicious-hits-threshold "$((1 << 33))" \
    --exclude-unreachable-branches --exclude-throw-branches \
    --sonarqube "$evidence/coverage.xml" --print-summary "$build"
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
print(f"Generic Coverage XML contains {len(files)} production source paths")
PY
