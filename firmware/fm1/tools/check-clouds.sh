#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
export OPENBLAS_NUM_THREADS=1
ulimit -c 0
D="$FM_ROOT/F10-work"
echo "88aed8dfeffe325c6bfa55e6f3021996382cd54987a57b33465c6159e8fa1e62  $FM_ROOT/F09-R2-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F09-R2-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
echo "b66dba134043003f72da0397c5b505b75119b4882280a27e5d23272befd82e30  $FM_ROOT/F09-R3-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F09-R3-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
src=$PWD
out="$FM_ROOT/out/f10"
t="$out/build/host"
cd "$out"
flags=(-DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04 -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
gcc "${san[@]}" "${flags[@]}" -c "$src/tests/clouds_app.c" -o "$D/clouds-app.o"
g++ "${san[@]}" "$D/clouds-app.o" "$t/kernel.o" -lm -o "$D/clouds-app"
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/clouds_app.c" -o "$D/clouds-fast.o"
clang++ "$D/clouds-fast.o" "$t/kernel-fast.o" -lm -o "$D/clouds-fast"
"$D/clouds-app"
"$D/clouds-fast"
"$t/instrument" "$D/panel" "$src/tests/clouds.events" > "$D/logs/panel.log"
for i in 10 3 5 4 6 9;do
    for wet in 0 1;do
        "$D/clouds-fast" "$i" "$wet" "$D/demo-$i-$wet.pcm"
    done
    "$D/clouds-fast" "$i" 0 "$D/board-$i-orig.pcm" 1
    "$D/clouds-fast" "$i" 0 "$D/board-$i-fine.pcm" 2
    "$D/clouds-fast" "$i" 1 "$D/board-$i-wet.pcm" 2
done
"$D/clouds-app" 10 1 "$D/san-fine.pcm"
cmp "$D/san-fine.pcm" "$D/demo-10-1.pcm"
"$D/clouds-app" 10 1 "$D/san-board.pcm" 2
cmp "$D/san-board.pcm" "$D/board-10-wet.pcm"
for f in fx.pcm factory.pcm recall.bin boot.wav matched.wav effects.wav motion.pcm song.wav classic.wav owners.wav default.wav voice.wav dual.wav;do
    cmp "$t/$f" "$FM_ROOT/out/f08/build/host/$f"
    sha256sum "$t/$f"
done
echo "PASS F08 matched output and recall parity"
python3 "$src/tools/clouds_native.py" "$D" |tee "$D/logs/bridge.log"
python3 "$src/tests/clouds_stack.py" "$out/build" "$D/logs/stack.json" |tee "$D/logs/stack.log"
previous=("$FM_ROOT"/F09-R3-review/Listen/*.wav)
test "${#previous[@]}" -eq 30
for f in "${previous[@]}";do cmp "$f" "$D/listen/${f##*/}";done
echo "PASS all 30 R3 WAV files identical, including all six Fine board plus Clouds renders"
