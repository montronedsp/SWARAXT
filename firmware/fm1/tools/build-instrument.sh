#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
ulimit -c 0
src=$PWD
stage=f07r1
mode=instrument
extra=()
if [[ ${1:-} == clouds ]];then
    shift
    stage=f10
    mode=fx
    extra=(-DSWARA_F08 -DSWARA_F09)
elif [[ ${1:-} == fx ]];then
    shift
    stage=f08
    mode=fx
    extra=(-DSWARA_F08)
fi
out="$FM_ROOT/out/$stage"
ev="$FM_ROOT/evidence-$stage"
if [[ ${1:-} == replay ]];then
    out="$out-replay"
    ev="$ev/replay"
elif [[ $# != 0 ]];then exit 2;fi
source tools/classic-prepare.sh
target=$mode
if [[ $stage == f10 ]];then
    target=clouds
fi
if [[ $mode == fx ]];then
    echo "7acc03cfef6ea5e892989131e6747f0b49347937c0331d7acfb943483ffb8c2c  $FM_ROOT/F07-R1-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
    (cd "$FM_ROOT/F07-R1-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
    bash tools/check-fx.sh "$out" "$ev"
fi
echo "000eb7e0ba668adfcee97da684b5ee1d7d5dd8f647b7e5e32aa53184e5b3468e  $FM_ROOT/F07-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F07-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
echo "b001c1585d207c220313a8a2dccbadebdc52cdd9d7baad89bf1ba66b4d5780fb  $FM_ROOT/F05-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F05-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
bash tools/probe-factory.sh "$out"
python3 tools/factory.py "$out"
echo "38253416e2e9ececb190cf163c1096a66a672036fe7fcee887fb4694fc677574  $FM_ROOT/F06-review/REVIEW-SHA256SUMS.txt" |sha256sum -c -
(cd "$FM_ROOT/F06-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
python3 tools/instrument_screen.py "$out" "$FM_ROOT/refs/f06/header.svg"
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
bash tools/intonation.sh "$out" |tee "$ev/desktop-sequence.log"
python3 tools/dual_source.py "$out"
python3 tools/mod_source.py "$out/integer_mod.hpp"
python3 tools/voice_tables.py "$FM_ROOT/out/f02/host" "$out/swara_tables.h" "$out/dual_tables.h" "$out/lfo_table.h"
cp "$FM_ROOT/F03-D-review/Source/classic_pairs.inc" "$out/"
for t in swara_tables.h dual_tables.h trim_table.h integer_osc.hpp integer_mix.hpp classic_rom.h;do
    cmp "$out/$t" "$FM_ROOT/F03-D-review/Source/$t"
done
cp -R platform/. "$out/"
cp ui/navigation.h device/* dsp/* "$out/"{swara_tables.h,dual_tables.h,trim_table.h,integer_osc.hpp,integer_mix.hpp,integer_mod.hpp,lfo_table.h,classic_rom.h,classic_pairs.inc,sequence_rom.h,factory_bank.h,splash_rom.h,pitch_rom.h} "$out/firmware/src/"
if [[ $mode == fx ]];then cp "$out/fx_rom.h" "$out/firmware/src/";fi
cp tests/*.events "$out/"
# Match the prior smoke fixture's Saw Bass selection, now browser position 47.
sed 's/^600 enc 6 1$/600 enc 6 47/' tests/song-smoke.events > "$out/smoke.events"
# Same parameter, delta and timestamp as F04. K4 on HOME now changes LFO2.
sed '/^1550 enc 5 35$/c\1500 btn 6\n1510 enc 1 -3\n1550 enc 3 35\n1580 enc 1 3\n1600 btn 8' "$src/tests/classic.events" > "$out/classic.events"
cd "$out"
: > "$ev/commands.jsonl"
PYTHONPATH="$FM_ROOT/evidence/trace" FM_COMMAND_LOG="$ev/commands.jsonl" sh build.sh --board fm1 "--$target"
"$JIELI_TOOLCHAIN/common/bin/objdump" -h -t build/dinghy.elf > build/dinghy.map
cmp build/loader/ota.bin "$FM_ROOT/out/f03d/build/loader/ota.bin"
node "$src/tests/check-package.mjs" "--$target" "${1:+--replay}" |tee "$ev/package.json"
python3 "$src/tests/check_voice_target.py" "--$target" |tee "$ev/target.log"
export MPLCONFIGDIR="$FM_ROOT/cache/matplotlib" OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 FM_EVIDENCE="$ev"
flags=("${extra[@]}" -Wall -Wextra -Wno-unused-function -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DSWARA_F04 -DSWARA_F05 -DSWARA_F06 -DSWARA_F07 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
g++ -std=c++14 "${san[@]}" "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel.o
host_app(){
    gcc "${san[@]}" "${flags[@]}" -c "$1" -o build/host/"$2".o
    g++ "${san[@]}" build/host/"$2".o build/host/kernel.o -lm -o build/host/"$2"
}
host_app firmware/src/swara.c instrument
if [[ $mode == fx ]];then
    host_app "$src/tests/fx_app.c" fx-app
    build/host/fx-app build/host/fx.pcm |tee "$ev/fx-app.log"
    build/host/instrument build/host/effects effects.events > "$ev/effects-host.log"
fi
host_app "$src/tests/instrument_app.c" instrument-app
build/host/instrument-app |tee "$ev/instrument-app.log"
flags+=(-DFM_MATCH_F06)
host_app firmware/src/swara.c fm1
unset 'flags[-1]'
host_app "$src/tests/factory_app.c" factory-app
build/host/factory-app build/host/factory.pcm build/host/recall.bin |tee "$ev/factory-app.log"
cmp build/host/factory.pcm "$FM_ROOT/out/f06/build/host/factory.pcm"
python3 "$src/tests/factory_check.py" "$out" "$ev" |tee "$ev/factory-check.log"
host_app "$src/tests/guard.c" guard
build/host/guard
for script in factory instrument; do
    build/host/instrument build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
echo "F06 matched start fixture only / Dry + Free"
for script in smoke owners voice dual classic motion; do
    build/host/fm1 build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
build/host/fm1 build/host/default > "$ev/default-host.log"
cmp splash.ppm build/host/factory-1800.ppm
gcc "${san[@]}" -I. -Ifirmware/src "$src/tests/sunrise.c" -o build/host/sunrise
build/host/sunrise |python3 "$src/tests/sunrise.py"
python3 - <<'PY'
from PIL import Image
for i,ms in [(0,40),(10,400),(20,800),(36,1800)]:
    frame=Image.open(f"build/host/instrument-{ms}.ppm")
    # The host snapshots the panel before the current poll's UI pass.
    assert frame.size==(240,240)
    if i in (0,36):assert frame.tobytes()==Image.open(f"sun-{i}.png").tobytes()
PY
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
if [[ $mode == fx ]];then
    clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/fx_app.c" -o build/host/fx-fast.o
    clang++ build/host/fx-fast.o build/host/kernel-fast.o -lm -o build/host/fx-fast
    build/host/fx-fast build/host/fx-fast.pcm > "$ev/fx-fast.log"
    cmp build/host/fx{,-fast}.pcm
    cmp "$ev/fx-app.log" "$ev/fx-fast.log"
fi
clang -O3 -funsigned-char "${flags[@]}" -c "$src/tests/instrument_app.c" -o build/host/instrument-fast.o
clang++ build/host/instrument-fast.o build/host/kernel-fast.o -lm -o build/host/instrument-fast
build/host/instrument-fast > "$ev/instrument-fast.log"
cmp "$ev/instrument-app.log" "$ev/instrument-fast.log"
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
bash tools/check-song.sh "$out" "$ev" "$mode" "$stage"
if [[ $stage == f10 ]];then bash tools/check-save-midi.sh "$out" "$ev";fi
cmp "$out/build/host/song.wav" "$FM_ROOT/out/f05/build/host/song.wav"
python3 tools/song_audio.py "$out" "$ev" |tee "$ev/song-audio.log"
bash tools/check-mod.sh "$out" "$ev" "$mode"
bash tools/check-sequence.sh "$out" "$ev"
python3 tools/motion_audio.py "$out/build/host/motion.pcm" "$ev" |tee "$ev/audio.log"
if [[ $mode == fx ]];then bash tools/check-fx-audio.sh "$out" "$ev";fi
