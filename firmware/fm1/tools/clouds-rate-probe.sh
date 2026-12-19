#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
export OPENBLAS_NUM_THREADS=1
D="$FM_ROOT/F09R4-work"
mkdir -p "$D/r1" "$D/logs"
old=7eb8a9a88c99c783b07217dc967450a584fd7993
for f in clouds.h clouds_rate.h; do
    git show "$old:firmware/fm1/dsp/$f" > "$D/r1/$f"
    cmp "$D/r1/$f" "$FM_ROOT/out/f09r1/firmware/src/$f"
done
cmp "$D/cloud_src.h" "$FM_ROOT/out/f09r1/firmware/src/cloud_src.h"
g++ -std=c++14 -O2 -I"$D/r1" -I"$D" tests/clouds_unity.cpp -o "$D/unity-r1"
g++ -std=c++14 -O2 -Idsp -I"$D" tests/clouds_unity.cpp -o "$D/unity-corrected"
python3 tools/clouds_rate_probe.py "$D" |tee "$D/logs/rate-probe.log"
g++ -std=c++14 -O2 -I"$D/r1" -I"$D" tests/clouds_through.cpp -o "$D/through-r1"
g++ -std=c++14 -O2 -Idsp -I"$D" tests/clouds_through.cpp -o "$D/through-corrected"
test "$(find "$D/listen" -name '* - Dry.wav' -type f |wc -l)" = 6
python3 tools/clouds_bridge.py "$D" "$D/cloud_src.h" |tee "$D/logs/legacy-bridge.log"
