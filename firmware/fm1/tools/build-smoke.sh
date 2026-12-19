#!/bin/bash
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
test "$PWD" = "$FM_ROOT/SWARAXT/firmware/fm1"
out="$FM_ROOT/out/f01c"
mkdir -p "$out" "$out/build/host"
cp -R platform/. "$out/"
cp ui/navigation.h "$out/firmware/src/"
cp tests/smoke.events tests/owners.events "$out/"
cd "$out"
export PYTHONPATH="$FM_ROOT/evidence/trace"
export FM_COMMAND_LOG="$FM_ROOT/evidence/f01c-commands.jsonl"
flags=(-Wall -Wextra -Wno-unused-function -DDINGHY_HOST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all "${flags[@]}" firmware/src/dinghy.c -o build/host/smoke
build/host/smoke build/host/smoke smoke.events > "$FM_ROOT/evidence/f01c-host.log"
build/host/smoke build/host/default > "$FM_ROOT/evidence/f01c-default.log"
build/host/smoke build/host/owners owners.events > "$FM_ROOT/evidence/f01c-owners.log"
python3 "$FM_ROOT/SWARAXT/firmware/fm1/tests/check_smoke.py"
sh build.sh --board fm1
for f in build/dinghy build/loader/loader; do
    "$JIELI_TOOLCHAIN/common/bin/objdump" -h -t "$f.elf" > "$f.map"
done
