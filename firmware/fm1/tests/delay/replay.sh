#!/bin/bash
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
# Run this on two fresh trees produced by tools/build-f12.sh live and dly.
set -euo pipefail
mount=${FM_BUILD_MOUNT:?Set the dedicated build mount}
mountpoint -q "$mount" && test -w "$mount" || exit 1
t=$(cd "$(dirname "$0")" && pwd -P)
for path in "$1" "$2" "${TMPDIR:?}";do
    case "$(realpath -e "$path")" in "$(realpath -e "$mount")"/*) ;; *) exit 2 ;; esac
done
J=$(mktemp -d "$TMPDIR/delay.XXXXXXXX")
export J
mkdir "$J"/{work,audio,evidence,tmp}
export TMPDIR="$J/tmp" PYTHONDONTWRITEBYTECODE=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
echo "$J"
flags=(-DSWARA_F11=1 -DSWARA_SCHED_TRACE=1 -DSWARA_SCHED_REDRAW=1 -DSWARA_SCHED_SERVICE=1
       -DSWARA_SCHED_EARLY=1 -DSWARA_F12=1 -DSWARA_F12_BANK=1 -DSWARA_F12_LIVE=1 -Ibuild/gen
       -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04
       -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST
       -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -O3 -funsigned-char)
for tag in live dly; do
    if [[ $tag == live ]];then cd "$1";else cd "$2";flags+=(-DSWARA_F12_DLY=1);fi
    test -f "build/SWARA-FM-F12-$tag.fwsc"
    clang -fPIC -shared "${flags[@]}" "$t/../delay_probe.c" -o "$J/work/$tag.so"
    clang++ -std=c++14 "${flags[@]}" -c firmware/src/dual.cpp -o "$J/work/kernel-$tag.o"
    for src in music bench;do
        file="$t/../delay_music.c"
        if [[ $src == bench ]];then file="$t/bench.c";fi
        clang "${flags[@]}" -c "$file" -o "$J/work/$src-$tag.o"
        clang++ "$J/work/$src-$tag.o" "$J/work/kernel-$tag.o" -lm -o "$J/work/$src-$tag"
    done
    for p in 1 4 8 10 12;do "$J/work/music-$tag" "$p" "$J/work/p$p-$tag.pcm";done
done
for p in 1 4 8 10 12;do cmp "$J/work/p$p-live.pcm" "$J/work/p$p-dly.pcm";done
for mode in fast san;do
    if [[ $mode == fast ]];then opts=(-O3 -funsigned-char);else opts=(-O2 -fsanitize=address,undefined -fno-sanitize-recover=all);fi
    for name in delay_integrity delay_tables delay_dc;do
        g++ "${opts[@]}" -std=c++14 -DSWARA_F12_DLY -DSWARA_F12_LIVE -DDINGHY_HOST -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F09 -Ifirmware/src "$t/../$name.cpp" -o "$J/work/$name-$mode"
        "$J/work/$name-$mode" > "$J/evidence/$name-$mode.log"
    done
done
g++ -std=c++17 -O3 -fPIC -shared "$t/reference.cpp" -o "$J/work/ref.so"
for name in measure rates listening full_app bench;do
    python3 -B "$t/$name.py" | tee "$J/evidence/$name.log"
done
echo "$J"
