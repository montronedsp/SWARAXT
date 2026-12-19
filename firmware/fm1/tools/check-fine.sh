#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
ulimit -c 0
D="$FM_ROOT/F09R4-work"
mkdir -p "$D/logs"
args=(-DSWARA_F09 -std=c++17 -ffp-contract=off -Idsp -I"$FM_ROOT/out/f09r4" tests/fx_fine.cpp)
g++ -O1 -fsanitize=address,undefined -fno-sanitize-recover=all "${args[@]}" -o "$D/fine-san"
"$D/fine-san" |tee "$D/logs/fine-san.log"
clang++ -O3 -funsigned-char "${args[@]}" -o "$D/fine-fast"
"$D/fine-fast" > "$D/logs/fine-fast.log"
cmp "$D/logs"/fine-{san,fast}.log
