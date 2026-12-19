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
t=build/host
mkdir -p "$t"
# Compile the actual target packet decoders and queue reader in the host
# fixture. Leave MMIO, timer, DMA and OTA outside this RAM-only test.
python3 - > "$t/wire.inc" <<'PY'
from pathlib import Path
def take(file,start,end):
    s=Path("firmware/src",file+".c").read_text()
    i=s.index(start)
    return s[i:s.index(end,i)]
Path("build/host/sector.inc").write_text(take("platform","static uint32_t crc32(","/* slot i:"))
print(take("usb","static void midi_in_event(uint32_t pkt)","/* one EP1 OUT"))
print(take("midi_uart","static struct {","static void uart_midi_init"))
print(take("midi_uart","static uint32_t um_len","/* the bytes the DMA"))
print(take("platform","static int midi_get(","static void midi_send(").replace("midi_get(","wire_get("))
PY
flags=(-DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04 -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DSWARA_F08 -DSWARA_F09 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -I"$t")
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/save_midi.c" -o "$t/save-fast.o"
clang++ "$t/save-fast.o" "$t/kernel-fast.o" -lm -o "$t/save-fast"
timeout 120 "$t/save-fast" |tee "$ev/save-fast.log"
gcc "${san[@]}" "${flags[@]}" -c "$src/tests/save_midi.c" -o "$t/save-midi.o"
g++ "${san[@]}" "$t/save-midi.o" "$t/kernel.o" -lm -o "$t/save-midi"
timeout 180 "$t/save-midi" |tee "$ev/save-midi.log"
cmp "$ev/save-fast.log" "$ev/save-midi.log"
