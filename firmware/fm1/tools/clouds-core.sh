#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
export OPENBLAS_NUM_THREADS=1
ulimit -c 0
D="$FM_ROOT/F09R4-work"
ref="$FM_ROOT/F09-work/original"
review="$FM_ROOT/F09-review"
mkdir -p "$D/logs" "$D/audio"
echo "37cfed531fedc91407a2f51c42c002bbc0b52574a7b559fee44a6021cd36c58c  $review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
echo "38b56f5fe6c465822939fab6f210d0b2e74a45a4794cd4f8b50a02cf8d095010  $review/Reference32/manifest.json" |sha256sum -c -
test "$(git -C "$ref" rev-parse HEAD)" = f4cfa7697095a28d292bff758beb51deb49b5a86
test "$(git -C "$ref/stmlib" rev-parse HEAD)" = e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
git -C "$ref" diff --quiet HEAD
git -C "$ref/stmlib" diff --quiet HEAD
args=(-DTEST -std=c++14 -Idsp -I"$ref" -I"$FM_ROOT/F09-review/Source/ROM" -ffp-contract=off)
g++ -DTEST -O2 -std=c++14 -ffp-contract=off -I"$ref" host/clouds_original.cpp -o "$D/original-render"
python3 tools/clouds_src.py "$D/cloud_src.h" > "$D/logs/legacy-converter.log"
cmp "$D/cloud_src.h" "$review/Source/ROM/cloud_src.h"
san=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
g++ "${san[@]}" "${args[@]}" tests/clouds_core.cpp -o "$D/core-san"
clang++ -O3 -funsigned-char "${args[@]}" tests/clouds_core.cpp -o "$D/core-fast"
"$D/core-san"
"$D/core-fast"
g++ "${san[@]}" "${args[@]}" tests/clouds_long.cpp -o "$D/limit"
"$D/limit" |tee "$D/logs/long.log"
python3 tools/clouds_compare.py "$D" core-san core-fast "$review"
