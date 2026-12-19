#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
ulimit -c 0
src=$PWD
D="$FM_ROOT/F10-work"
r4="$FM_ROOT/F09-R4-review"
echo "f4e9cba9c5d3e4ba1dc108dc7ab7f8c35cb7756fdbb6dd7ca44af71f8e4a255d  $r4/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$r4" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
mkdir -p "$D/sealed"
tar xzf "$r4/Source/FM1-F09-R4-source.tar.gz" -C "$D/sealed"
flags=(-DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04
       -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST
       -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
for n in f09r4 f10;do
    cd "$FM_ROOT/out/$n"
    app="$src"
    if [[ $n == f09r4 ]];then app="$D/sealed/firmware/fm1";else flags+=(-DCHECK_R4);fi
    for f in "$app"/{device,dsp}/* "$app/ui/navigation.h" "$r4"/Source/ROM/*; do
        cmp "$f" "firmware/src/${f##*/}"
    done
    cmp "$app/platform/firmware/src/smoke.h" firmware/src/smoke.h
    clang++ -O3 -std=c++14 -funsigned-char "${flags[@]}" -c firmware/src/dual.cpp -o "$D/kernel-$n.o"
    clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/clouds_parity.c" -o "$D/drive-$n.o"
    clang++ "$D/drive-$n.o" "$D/kernel-$n.o" -lm -o "$D/drive-$n"
    "$D/drive-$n" "$D/output-$n.bin"
done
san=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
gcc "${san[@]}" "${flags[@]}" -c "$src/tests/clouds_parity.c" -o "$D/drive-san.o"
g++ "${san[@]}" "$D/drive-san.o" build/host/kernel.o -lm -o "$D/drive-san"
"$D/drive-san" "$D/output-san.bin"
cd "$D"
cmp output-f09r4.bin output-f10.bin
cmp output-f10.bin output-san.bin
sha256sum output-{f09r4,f10,san}.bin
echo "PASS R4 and F10 stereo PCM, both delay planes, board DAC and DC snapshots identical"
