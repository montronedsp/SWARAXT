#!/bin/bash
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
# Supply the three absolute output directories from build-f12.sh live, dly, modes.
set -euo pipefail
mount=${FM_BUILD_MOUNT:?Set the dedicated build mount}
mountpoint -q "$mount" && test -w "$mount" || exit 1
t=$(cd "$(dirname "$0")" && pwd -P)
for path in "$1" "$2" "$3" "${TMPDIR:?}";do
    case "$(realpath -e "$path")" in "$(realpath -e "$mount")"/*) ;; *) exit 2 ;; esac
done
work=$(mktemp -d "$TMPDIR/delay-modes.XXXXXXXX")
export TMPDIR="$work" PYTHONDONTWRITEBYTECODE=1
flags=(-DSWARA_F11=1 -DSWARA_SCHED_TRACE=1 -DSWARA_SCHED_REDRAW=1 -DSWARA_SCHED_SERVICE=1
       -DSWARA_SCHED_EARLY=1 -DSWARA_F12=1 -DSWARA_F12_BANK=1 -DSWARA_F12_LIVE=1 -Ibuild/gen
       -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04
       -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST
       -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
run(){
    local tag=$1 dir=$2 mode=$3
    shift 3
    local bin="$work/$tag" cc=clang ld=clang++
    local opt=(-O3 -funsigned-char)
    if [[ $tag == san ]];then
        cc=gcc;ld=g++;opt=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
    fi
    # Send host screenshots into scratch, never the source or a sealed build.
    mkdir -p "$bin/build/host"
    ln -s "$dir/firmware" "$bin/firmware"
    ln -s "$dir/build/gen" "$bin/build/gen"
    cd "$bin"
    "$ld" -std=c++14 "${opt[@]}" "${flags[@]}" "$@" -c firmware/src/dual.cpp -o kernel.o
    "$cc" "${opt[@]}" "${flags[@]}" "$@" -c "$t/../delay_modes.c" -o main.o
    "$ld" "${opt[@]}" main.o kernel.o -lm -o tour
    if [[ $mode == both ]];then
        ./tour
        ./tour 0 hd.pcm
        ./tour 1 legacy.pcm
        cmp hd.pcm "$work/live-hd/hd.pcm"
        cmp legacy.pcm "$work/live-legacy/legacy.pcm"
        sha256sum hd.pcm legacy.pcm
    elif [[ $mode == hd ]];then
        ./tour 0 hd.pcm
    else
        ./tour 1 legacy.pcm
    fi
}
test -f "$1/build/SWARA-FM-F12-live.fwsc"
test -f "$2/build/SWARA-FM-F12-dly.fwsc"
test -f "$3/build/SWARA-FM-F12-modes.fwsc"
run live-legacy "$1" legacy
run live-hd "$2" hd -DSWARA_F12_DLY=1
for tag in fast san;do
    run "$tag" "$3" both -DSWARA_F12_DLY=1 -DSWARA_F12_MODES=1
done
python3 -B - <<'PY'
from pathlib import Path
a=Path('hd.pcm').read_bytes()
b=Path('legacy.pcm').read_bytes()
k=620*256*8
assert len(a)==len(b)==16*k
diff=[p+1 for p in range(16) if a[p*k:(p+1)*k]!=b[p*k:(p+1)*k]]
assert diff==[6,7,8,11,12,13,14],diff
print('PASS HD = 91431, Legacy = 91430, 2539520 stereo frames per engine and build')
PY
echo "$work"
