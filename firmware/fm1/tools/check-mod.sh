#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=${1:-"$FM_ROOT/out/f04"}
ev=${2:-"$FM_ROOT/evidence-f04"}
port=../../Source/Engine/ShruthiPort
bank=../../third_party/shruthi-1
ref="$FM_ROOT/out/f02/host"
echo "bc75ca102f3b2f85a7371e0280132281a90951095a9c9a15de0518b149ebe153  $ref/libnative.a" |sha256sum -c -
args=(-std=c++17 -DSWARA_F04 -DFM02_TRACE -DSWARAXT_USE_AVRLIB_HD_VOICE=1 -Idsp -I"$out" -I"$port/include_first" -I"$port/adapted" -I"$port/adapted/shruthi" -I"$bank" -I"$bank/shruthi" -I"$bank/midi" -I../../Source -I"$ref/generated")
if [[ ${3:-} == song ]];then args+=(-DSWARA_F05);fi
if [[ ${3:-} == instrument || ${3:-} == fx ]];then args+=(-DSWARA_F05 -DSWARA_F06 -DSWARA_F07);fi
if [[ ${3:-} == fx ]];then args+=(-DSWARA_F08);fi
if [[ ${3:-} == factory ]];then args+=(-DSWARA_F05 -DSWARA_F06);fi
g++ -O2 "${args[@]}" tests/mod_compare.cpp "$ref/libnative.a" -o "$out/build/host/compare-mod"
"$out/build/host/compare-mod" |tee "$ev/compare-mod.log"
clang++ -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all "${args[@]}" tests/mod_compare.cpp "$ref/libnative.a" -o "$out/build/host/compare-mod-san"
"$out/build/host/compare-mod-san" > "$ev/compare-mod-san.log"
cmp "$ev/compare-mod.log" "$ev/compare-mod-san.log"
g++ -O3 "${args[@]}" host/dual_compare.cpp dsp/dual.cpp "$ref/libnative.a" -o "$out/build/host/neutral"
"$out/build/host/neutral" "$out/neutral.bin" |tee "$ev/neutral.log"
cmp "$out/neutral.bin" "$FM_ROOT/out/f02/compare.bin"
