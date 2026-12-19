#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ulimit -c 0
src=$PWD
out="$FM_ROOT/out/f06"
ev="$FM_ROOT/evidence-f06"
if [[ ${1:-} == replay ]];then
    out="$FM_ROOT/out/f06-replay"
    ev="$FM_ROOT/evidence-f06/replay"
elif [[ $# != 0 ]];then exit 2;fi
source tools/classic-prepare.sh
echo "b001c1585d207c220313a8a2dccbadebdc52cdd9d7baad89bf1ba66b4d5780fb  $FM_ROOT/F05-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F05-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
bash tools/probe-factory.sh "$out"
python3 tools/factory.py "$out"
python3 tools/splash.py "$out" "$FM_ROOT/refs/f06/header.svg"
gcc -I"$out" tests/splash.c -o "$out/build/host/check-splash"
"$out/build/host/check-splash" > "$out/splash.ppm"
echo "b18843d2f1ca506cf3785f9b3f5f74c355a742f363859738d2248a4c1384c591  $FM_ROOT/F04-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F04-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
echo "f95f9d13ba958139101e435f6f6c984868672931ced1da94ad98d39e441a3713  $FM_ROOT/F03-D-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F03-D-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
sha256sum -c "$FM_ROOT/evidence/compiler.sha256"
test "$(git -C "$FM_ROOT/refs/mflasher" rev-parse HEAD)" = 8fbece7348d758ac284325eed455781675ac95ff
git -C "$FM_ROOT/refs/mflasher" diff --quiet HEAD -- web/lib
python3 tools/sequence_tables.py "$FM_ROOT/out/f02/host" "$out/sequence_rom.h"
python3 tools/dual_source.py "$out"
python3 tools/mod_source.py "$out/integer_mod.hpp"
python3 tools/voice_tables.py "$FM_ROOT/out/f02/host" "$out/swara_tables.h" "$out/dual_tables.h" "$out/lfo_table.h"
cp "$FM_ROOT/F03-D-review/Source/classic_pairs.inc" "$out/"
for t in swara_tables.h dual_tables.h trim_table.h integer_osc.hpp integer_mix.hpp classic_rom.h;do
    cmp "$out/$t" "$FM_ROOT/F03-D-review/Source/$t"
done
cp -R platform/. "$out/"
cp ui/navigation.h device/* dsp/* "$out/"{swara_tables.h,dual_tables.h,trim_table.h,integer_osc.hpp,integer_mix.hpp,integer_mod.hpp,lfo_table.h,classic_rom.h,classic_pairs.inc,sequence_rom.h,factory_bank.h,splash_rom.h} "$out/firmware/src/"
cp tests/*.events "$out/"
cp tests/song-smoke.events "$out/smoke.events"
cd "$out"
: > "$ev/commands.jsonl"
PYTHONPATH="$FM_ROOT/evidence/trace" FM_COMMAND_LOG="$ev/commands.jsonl" sh build.sh --board fm1 --factory
"$JIELI_TOOLCHAIN/common/bin/objdump" -h -t build/dinghy.elf > build/dinghy.map
cmp build/loader/ota.bin "$FM_ROOT/out/f03d/build/loader/ota.bin"
node "$src/tests/check-package.mjs" --factory "${1:+--replay}" |tee "$ev/package.json"
python3 "$src/tests/check_voice_target.py" --factory |tee "$ev/target.log"
export MPLCONFIGDIR="$FM_ROOT/cache/matplotlib" OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 FM_EVIDENCE="$ev"
flags=(-Wall -Wextra -Wno-unused-function -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04 -DSWARA_F05 -DSWARA_F06 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
g++ -std=c++14 "${san[@]}" "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel.o
host_app(){
    gcc "${san[@]}" "${flags[@]}" -c "$1" -o build/host/"$2".o
    g++ "${san[@]}" build/host/"$2".o build/host/kernel.o -lm -o build/host/"$2"
}
host_app firmware/src/swara.c fm1
host_app "$src/tests/factory_app.c" factory-app
build/host/factory-app build/host/factory.pcm build/host/recall.bin |tee "$ev/factory-app.log"
python3 "$src/tests/factory_check.py" "$out" "$ev" |tee "$ev/factory-check.log"
host_app "$src/tests/guard.c" guard
build/host/guard
for script in smoke owners voice dual classic motion factory; do
    build/host/fm1 build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
build/host/fm1 build/host/default > "$ev/default-host.log"
cmp splash.ppm build/host/factory-100.ppm
FM_SMOKE_LOG="$ev/smoke-host.log" python3 "$src/tests/check_smoke.py"
for take in default owners voice dual classic motion; do
    cmp "build/host/$take.wav" "$FM_ROOT/out/f04/build/host/$take.wav"
    echo "F04 $take PCM identical"
done
host_app "$src/tests/classic_note53.c" n53
build/host/n53 build/host/n53.pcm |tee "$ev/n53.log"
cmp build/host/n53.pcm "$FM_ROOT/out/f04/build/host/n53.pcm"
host_app "$src/tests/classic_active.c" active
build/host/active |tee "$ev/active.log"
host_app "$src/tests/mod_app.c" motion-app
build/host/motion-app build/host/motion.pcm |tee "$ev/mod-app.log"
clang++ -O3 -std=c++14 -funsigned-char "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel-fast.o
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/factory_app.c" -o build/host/factory-fast.o
clang++ build/host/factory-fast.o build/host/kernel-fast.o -lm -o build/host/factory-fast
build/host/factory-fast build/host/factory-fast.pcm build/host/recall-fast.bin > "$ev/factory-fast.log"
cmp build/host/factory{,-fast}.pcm
cmp build/host/recall{,-fast}.bin
cmp "$ev/factory-app.log" "$ev/factory-fast.log"
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/mod_app.c" -o build/host/mod-fast.o
clang++ build/host/mod-fast.o build/host/kernel-fast.o -lm -o build/host/mod-fast
build/host/mod-fast build/host/motion-fast.pcm > "$ev/mod-fast.log"
cmp build/host/motion{,-fast}.pcm
cmp build/host/motion.pcm "$FM_ROOT/out/f04/build/host/motion.pcm"
cmp "$ev/mod-app.log" "$ev/mod-fast.log"
cd "$src"
bash tools/check-song.sh "$out" "$ev" factory
cmp "$out/build/host/song.wav" "$FM_ROOT/out/f05/build/host/song.wav"
python3 tools/song_audio.py "$out" "$ev" |tee "$ev/song-audio.log"
bash tools/check-mod.sh "$out" "$ev" factory
bash tools/check-sequence.sh "$out" "$ev"
python3 tools/motion_audio.py "$out/build/host/motion.pcm" "$ev" |tee "$ev/audio.log"
