#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
ulimit -c 0
D="$FM_ROOT/F10-work"
ref="$FM_ROOT/F09-work/original"
test "$(git -C "$ref/stmlib" rev-parse HEAD)" = e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
git -C "$ref/stmlib" diff --quiet HEAD
mkdir -p "$D/logs"
args=(-DTEST -std=c++14 -Idsp -I"$ref" -ffp-contract=off tests/clouds_native.cpp)
clang++ -O3 -funsigned-char "${args[@]}" -o "$D/native-fast"
"$D/native-fast" |tee "$D/logs/native-fast.log"
g++ -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "${args[@]}" -o "$D/native-san"
"$D/native-san" |tee "$D/logs/native-san.log"
cmp "$D/logs/native-fast.log" "$D/logs/native-san.log"
