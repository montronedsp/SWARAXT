#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ulimit -c 0
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=$1
ev=$2
ref=../../Source/Engine/DspBoard
python3 tools/fx_rom.py "$out/fx_rom.h"
args=(-std=c++17 -ffp-contract=off -I"$ref" -Idsp -I"$out" tests/fx_reference.cpp "$ref"/Board{Processor,Effects,Filter,Resources}.cpp)
if [[ $out == "$FM_ROOT"/out/f10* ]];then args+=(-DSWARA_F09);fi
g++ -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "${args[@]}" -o "$out/build/host/fx-reference"
"$out/build/host/fx-reference" |tee "$ev/fx-reference.csv"
clang++ -O3 -funsigned-char "${args[@]}" -o "$out/build/host/fx-reference-fast"
"$out/build/host/fx-reference-fast" > "$ev/fx-reference-fast.csv"
cmp "$ev"/fx-reference{,-fast}.csv
echo "PASS all 16 SWARA effects, eight million raw native frames, post-DAC bounds and cross-compiler parity"
