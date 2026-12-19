#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ulimit -c 0
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
out=$1
ref="$FM_ROOT/refs/f06"
binary="$ref/Swara XT.vst3/Contents/x86_64-linux/Swara XT.so"
echo "122b8cb20a3295754acdc2b574d236239940a3c2fdc1be4c80989990d279fc63  $binary" | sha256sum -c -
mkdir -p "$out/programs" "$out/profile"
g++ -std=c++17 -O2 -I"$ref" host/factory_probe.cpp -ldl -o "$out/build/host/factory-probe"
export HOME="$out/profile" XDG_CONFIG_HOME="$out/profile/config" XDG_DATA_HOME="$out/profile/data"
unset DISPLAY WAYLAND_DISPLAY
timeout 35 "$out/build/host/factory-probe" "$binary" "$out/programs" > "$out/programs/names.tsv"
