#!/bin/bash
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
cd "$FM_ROOT/out/oracles/port"
gcc -I. -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -std=gnu99 shruthi_core.c "$FM_ROOT/SWARAXT/firmware/fm1/tests/boundaries.c" -lm -o bounded
./bounded
