#!/bin/bash
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
# Local FM-1 diagnostics only. No flasher, network or installation.
set -euo pipefail
case "${1:-}" in
    match|stage|bank|live|dly|modes|startup|rc) profile=$1 ;;
    *) echo "Usage: bash tools/build-f12.sh match|stage|bank|live|dly|modes|startup|rc" >&2; exit 2 ;;
esac
mount=${FM_BUILD_MOUNT:?Set the dedicated build mount}
mountpoint -q "$mount"
test -w "$mount"
root=$(realpath -e "${FM_ROOT:?Set the evidence and toolchain root}")
rom=$(realpath -e "$root/F10-review/Source/ROM")
src=$(cd "$(dirname "$0")/.." && pwd -P)
for path in "$root" "$rom" "${JIELI_TOOLCHAIN:?}" "${AC79_SDK:?}"; do
    case "$(realpath -e "$path")" in "$(realpath -e "$mount")"/*) ;; *) exit 2 ;; esac
done
test -z "${DINGHY_DEFS:-}"
export JIELI_DOCKER=0 PYTHONDONTWRITEBYTECODE=1
work=$(mktemp -d "$root/f12-$profile.XXXXXXXX")
export TMPDIR="$work/tmp" XDG_CACHE_HOME="$work/cache"
mkdir "$TMPDIR" "$XDG_CACHE_HOME"
cp -R "$src/platform/." "$work/"
cp "$src"/{device/*,dsp/*,ui/navigation.h} "$work/firmware/src/"
while read -r hash file; do
    test "$file" = "$(basename "$file")"
    cp "$rom/$file" "$work/firmware/src/"
done < "$src/tools/f12-rom-inputs.txt"
(cd "$work/firmware/src"; sha256sum --quiet -c "$src/tools/f12-rom-inputs.txt")
cd "$work"
sh build.sh --board fm1 --clouds --schedule "$profile"
"$JIELI_TOOLCHAIN/common/bin/objdump" -h -t build/dinghy.elf > build/dinghy.map
python3 "$src/tests/clouds_stack.py" build build/stack.json
echo "b3f2065d70e477e9da0a7510dcacd32c9d435ed999ac3e9c525b90865d51201f  build/loader/ota.bin" | sha256sum -c -
sha256sum build/dinghy.bin build/*.fwsc
echo "$work"
