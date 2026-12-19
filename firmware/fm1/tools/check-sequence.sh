#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=${1:-"$FM_ROOT/out/f05"}
ev=${2:-"$FM_ROOT/evidence-f05"}
port=../../Source/Engine/ShruthiPort
bank=../../third_party/shruthi-1
ref="$FM_ROOT/out/f02/host"
echo "bc75ca102f3b2f85a7371e0280132281a90951095a9c9a15de0518b149ebe153  $ref/libnative.a" |sha256sum -c -
args=(-std=c++17 -DSWARAXT_USE_AVRLIB_HD_VOICE=1 -Idsp -I"$out" -I"$port/include_first" -I"$port/adapted" -I"$port/adapted/shruthi" -I"$bank" -I"$bank/shruthi" -I"$bank/midi" -I../../Source -I"$ref/generated")
g++ -O2 "${args[@]}" tests/sequence_compare.cpp "$ref/libnative.a" -o "$out/build/host/compare-sequence"
"$out/build/host/compare-sequence" |tee "$ev/compare-sequence.log"
