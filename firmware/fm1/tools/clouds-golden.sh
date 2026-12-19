#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
dir=$FM_ROOT/F09-work
ref=$dir/original
test "$(git -C "$ref" rev-parse HEAD)" = f4cfa7697095a28d292bff758beb51deb49b5a86
test "$(git -C "$ref/stmlib" rev-parse HEAD)" = e3bd7c9cc00e4364166f9905c0509b6ffd0535ec
git -C "$ref" diff --quiet HEAD
git -C "$ref/stmlib" diff --quiet HEAD
g++ -DTEST -O2 -std=c++14 -ffp-contract=off -I"$ref" host/clouds_original.cpp -o "$dir/original-render"
bank="$FM_ROOT/out/f08/build/host/factory.pcm"
echo "dc2721eb8850db33ea1613cf8dd9037e1b9c3b55d5827b7a8a2c02eed255b4f4  $bank" |sha256sum -c -
OPENBLAS_NUM_THREADS=1 python3 tools/clouds_reference.py "$dir" "$bank"
