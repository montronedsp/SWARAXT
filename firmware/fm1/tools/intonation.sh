#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=$1
g++ -O2 -std=c++17 -I../../Source host/intonation.cpp ../../Source/Tuning/TuningTable.cpp -o "$out/build/host/intonation"
mapfile -t tunes < <(sed -nE 's#^ +"([^|]+)\|[^|]+\|([^"]+)".*#../../Source/Tuning/builtin/\1.scl|\2#p' ../../cmake/BuiltinTunings.cmake)
"$out/build/host/intonation" "${tunes[@]}" > "$out/pitch_rom.h"
python3 tests/desktop_sequence.py "$out/build/host" "$FM_ROOT/refs/f07/juce_Random.cpp"
g++ -std=c++17 -O2 -I../../Source -Idsp -I"$out" -I"$out/build/host" tests/compare_sequence.cpp ../../Source/Tuning/TuningTable.cpp -o "$out/build/host/compare-desktop"
"$out/build/host/compare-desktop" "${tunes[@]}"
