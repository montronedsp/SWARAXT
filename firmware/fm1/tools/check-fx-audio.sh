#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=$1
ev=$2
baseline="$FM_ROOT/F07-R1-review"
echo "7acc03cfef6ea5e892989131e6747f0b49347937c0331d7acfb943483ffb8c2c  $baseline/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$baseline" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
host="$out/build/host"
"$host/instrument" "$host/boot" "$baseline/Evidence/play.events" > "$ev/boot.log"
"$host/instrument" "$host/matched" "$baseline/Evidence/matched-classic.events" > "$ev/matched.log"
python3 tests/fx_audio.py "$out" "$ev" "$baseline" |tee "$ev/fx-audio.log"
