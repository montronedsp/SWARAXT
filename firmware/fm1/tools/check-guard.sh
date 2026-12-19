#!/bin/bash
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
cd "$FM_ROOT/SWARAXT/firmware/fm1"
gcc -std=gnu11 -O1 -g -DDINGHY_HOST -Iplatform/firmware/hal -Iplatform/firmware/src -Iplatform/firmware/gen -Iui -fno-sanitize-recover=all -fsanitize=address,undefined tests/guard.c -o "$FM_ROOT/out/f01c/build/host/guard"
"$FM_ROOT/out/f01c/build/host/guard" |tee "$FM_ROOT/evidence/f01c-guard.log"
