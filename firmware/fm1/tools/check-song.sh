#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
src=$PWD
out=$1
ev=$2
ulimit -c 0
cd "$out"
flags=(-DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04 -DSWARA_F05 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
if [[ ${3:-} == instrument || ${3:-} == fx ]];then flags+=(-DSWARA_F06 -DSWARA_F07);fi
if [[ ${3:-} == fx ]];then flags+=(-DSWARA_F08);fi
if [[ ${3:-} == factory ]];then flags+=(-DSWARA_F06);fi
if [[ ${4:-} == f10 ]];then flags+=(-DSWARA_F09);fi
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
t=build/host
gcc "${san[@]}" "${flags[@]}" -c "$src/tests/song_app.c" -o "$t/song-app.o"
g++ "${san[@]}" "$t/song-app.o" "$t/kernel.o" -lm -o "$t/song-app"
timeout 60 "$t/song-app" |tee "$ev/song-app.log"
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/song_app.c" -o "$t/song-fast.o"
clang++ "$t/song-fast.o" "$t/kernel-fast.o" -lm -o "$t/song-fast"
timeout 60 "$t/song-fast" > "$ev/song-fast.log"
cmp "$ev/song-app.log" "$ev/song-fast.log"
if [[ ${3:-} == instrument || ${3:-} == fx ]];then
    sed 's/^100 enc 6 1$/100 enc 6 59/' "$src/tests/song.events" > "$out/song.events"
elif [[ ${3:-} == factory ]];then
    sed 's/^100 enc 6 1$/100 enc 6 58/' "$src/tests/song.events" > "$out/song.events"
fi
"$t/fm1" "$t/song" "$out/song.events" > "$ev/song-host.log"
