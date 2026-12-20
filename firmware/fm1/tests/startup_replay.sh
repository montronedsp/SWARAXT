#!/bin/bash
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
# Replay the exact startup output from a built 91433 source tree on the host.
set -euo pipefail
mount=${FM_BUILD_MOUNT:?Set the dedicated build mount}
mountpoint -q "$mount"
test -w "$mount"
for path in "$1" "$2" "${TMPDIR:?}"; do
    case "$(realpath -e "$path")" in "$(realpath -e "$mount")"/*) ;; *) exit 2 ;; esac
done
src=$(cd "$(dirname "$0")" && pwd -P)
build=$(realpath -e "$1")
wav=$(realpath -e "$2")
work=$(mktemp -d "$TMPDIR/startup-replay.XXXXXXXX")
export TMPDIR="$work" PYTHONDONTWRITEBYTECODE=1
mkdir "$work/build" "$work/build/host"
ln -s "$build/firmware" "$work/firmware"
ln -s "$build/build/gen" "$work/build/gen"
cd "$work"
python3 -B "$src/../tools/startup_rom.py" "$wav" clean.wav startup_rom.h
cmp startup_rom.h firmware/src/startup_rom.h
sed -n '/^static int32_t abuf\[/,/^extern void isr_alnk0(void);/p' firmware/src/platform.c > build/host/irq.inc
flags=(-DSWARA_F11=1 -DSWARA_SCHED_TRACE=1 -DSWARA_SCHED_REDRAW=1 -DSWARA_SCHED_SERVICE=1
       -DSWARA_SCHED_EARLY=1 -DSWARA_F12=1 -DSWARA_F12_BANK=1 -DSWARA_F12_LIVE=1
       -DSWARA_F12_DLY=1 -DSWARA_F12_MODES=1 -DSWARA_F12_STARTUP=1 -Ibuild/gen
       -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04
       -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST
       -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -Ibuild/host)
for mode in fast san; do
    if [[ $mode == fast ]];then
        cc=clang;ld=clang++;opts=(-O3 -funsigned-char)
    else
        cc=gcc;ld=g++;opts=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
    fi
    "$ld" -std=c++14 "${opts[@]}" "${flags[@]}" -c firmware/src/dual.cpp -o kernel.o
    "$cc" "${opts[@]}" "${flags[@]}" -c "$src/startup_app.c" -o main.o
    "$ld" "${opts[@]}" main.o kernel.o -lm -o tour
    ./tour "$mode.pcm"
done
cmp fast.pcm san.pcm
python3 -B - <<'PY'
from pathlib import Path
import wave, hashlib
with wave.open('clean.wav','rb') as f:
    pcm=f.readframes(f.getnframes())
assert Path('fast.pcm').read_bytes()==pcm
print('PASS lossless source-to-DAC PCM and matching sanitizer output',hashlib.sha256(pcm).hexdigest())
PY
echo "$work"
