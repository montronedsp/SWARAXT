#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
src=$PWD
out="$FM_ROOT/out/f03d"
ev="$FM_ROOT/evidence-f03d"
if [[ ${1:-} == replay ]];then
    out="$FM_ROOT/out/f03d-replay"
    ev="$FM_ROOT/evidence-f03d/replay"
elif [[ $# != 0 ]];then exit 2;fi
ulimit -c 0
source tools/classic-prepare.sh
(cd "$FM_ROOT/F03-C-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
echo "06bb9addfc137432c46974a48e7bd8ee9df11b944ef25ecf7eaf756cc5f69af8  $FM_ROOT/out/f03c/measurements.bin" |sha256sum -c -
cmp "$FM_ROOT/out/f03c/firmware/src/classic.h" <(git -C "$FM_ROOT/SWARAXT" show 1a7b1a8a6aeb8c2df0a3762c102ae0cd7c0f6a25:firmware/fm1/dsp/classic.h)
sha256sum -c "$FM_ROOT/evidence/compiler.sha256"
test "$(git -C "$FM_ROOT/refs/mflasher" rev-parse HEAD)" = 8fbece7348d758ac284325eed455781675ac95ff
git -C "$FM_ROOT/refs/mflasher" diff --quiet HEAD -- web/lib
(cd "$FM_ROOT/F02-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
cmp "$FM_ROOT/out/f02/compare.bin" "$FM_ROOT/out/f02-replay/compare.bin"
echo "1e4fcbca03587591b92d01a9fa2f5df08bdfea15e8b74624e9bbc8de8fbe6db9  $FM_ROOT/out/f02/compare.bin" |sha256sum -c -
python3 tools/dual_source.py "$out"
python3 tools/voice_tables.py "$FM_ROOT/out/f02/host" "$out/swara_tables.h" "$out/dual_tables.h"
for t in swara_tables.h dual_tables.h trim_table.h integer_osc.hpp integer_mix.hpp;do
    cmp "$out/$t" "$FM_ROOT/F02-review/Source/$t"
done
(cd "$FM_ROOT/F03-B-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
OPENBLAS_NUM_THREADS=1 python3 tools/classic_fit.py "$out" |tee "$ev/kernel.log"
cp "$out/classic-kernel.csv" "$ev/"
cp -R platform/. "$out/"
cp "$out/classic_pairs.inc" ui/navigation.h device/* dsp/* "$out/"{swara_tables.h,dual_tables.h,trim_table.h,integer_osc.hpp,integer_mix.hpp,classic_rom.h} "$out/firmware/src/"
cp tests/*.events "$out/"
g++ -O3 -I"$FM_ROOT/out/f03c/firmware/src" "${ref[@]}" -DSWARA_F03_COMPACT host/classic_compare.cpp -o "$out/build/host/upper-c"
"$out/build/host/upper-c" "$out/upper-c.bin"
g++ -O3 "${ref[@]}" -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW host/classic_compare.cpp -o "$out/build/host/classic-compare"
(cd "$FM_ROOT/F03-A-review" && sha256sum --quiet -c REVIEW-SHA256SUMS.txt)
cmp "$out/classic_rom.h" "$FM_ROOT/F03-A-review/Source/classic_rom.h"
git -C "$FM_ROOT/SWARAXT" show 9c0c155ce47d90631dab3d3331947498e057ea76:firmware/fm1/dsp/classic.h > "$out/classic_a.h"
cmp "$out/classic_a.h" "$FM_ROOT/out/f03/firmware/src/classic.h"
g++ -O3 "${ref[@]}" tests/classic_laws.cpp -o "$out/build/host/laws"
"$out/build/host/laws" |tee "$ev/laws.log"
g++ -O3 "${ref[@]}" tests/classic_parity.cpp -o "$out/build/host/parity"
"$out/build/host/parity" |tee "$ev/parity.log"
clang++ -O2 -fsanitize=address,undefined -fno-sanitize-recover=all "${ref[@]}" tests/classic_parity.cpp -o "$out/build/host/parity-san"
"$out/build/host/parity-san" > "$ev/parity-san.log"
clang++ -O2 -fsanitize=address,undefined -fno-sanitize-recover=all "${ref[@]}" -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW tests/compact_fir.cpp -o "$out/build/host/direct"
"$out/build/host/direct" |tee "$ev/direct.log"
clang++ -O2 -fsanitize=address,undefined -fno-sanitize-recover=all "${ref[@]}" -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW tests/classic_preview.cpp -o "$out/build/host/preview"
"$out/build/host/preview" |tee "$ev/preview.log"
if [[ ${1:-} != replay ]];then
    g++ -O3 "${ref[@]}" host/classic_compare.cpp -o "$out/build/host/control"
    "$out/build/host/control" "$FM_ROOT/out/f02/compare.bin" "$out/control.bin" > "$ev/control.log"
    cmp "$out/control.bin" "$FM_ROOT/out/f03/san.bin"
    cmp "$out/control.bin" "$FM_ROOT/out/f03b/measurements.bin"
    clang++ -O2 -fsanitize=address,undefined -fno-sanitize-recover=all "${ref[@]}" -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW host/classic_compare.cpp -o "$out/build/host/san-compare"
    "$out/build/host/san-compare" "$FM_ROOT/out/f02/compare.bin" "$out/san.bin" "$out/san-upper.bin" > "$ev/sanitized.log"
fi
echo "73a30277f3c46874ce47d988ef98311c6c31a4de1d1913bec0596690cc2fec86  $FM_ROOT/out/f03/san.bin" |sha256sum -c -
cd "$out"
: > "$ev/commands.jsonl"
PYTHONPATH="$FM_ROOT/evidence/trace" FM_COMMAND_LOG="$ev/commands.jsonl" sh build.sh --board fm1 --classic
"$JIELI_TOOLCHAIN/common/bin/objdump" -h -t build/dinghy.elf > build/dinghy.map
cmp build/loader/ota.bin "$FM_ROOT/out/f02/build/loader/ota.bin"
python3 "$src/tests/check_voice_target.py" --classic-d |tee "$ev/target.log"
python3 "$src/tests/compare_fir_assembly.py" "$FM_ROOT/out/f03b/build/dinghy.dis" build/dinghy.dis |tee "$ev/assembly.log"
python3 "$src/tests/compare_classic_assembly.py" "$FM_ROOT/out/f03c/build/dinghy.dis" build/dinghy.dis |tee "$ev/circuit.log"
node "$src/tests/check-package.mjs" --classic-d "${1:+--replay}" |tee "$ev/package.json"
export MPLCONFIGDIR="$FM_ROOT/cache/matplotlib" OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 FM_EVIDENCE="$ev"
flags=(-Wall -Wextra -Wno-unused-function -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
g++ -std=c++14 "${san[@]}" "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel.o
host_app(){
    gcc "${san[@]}" "${flags[@]}" -c "$1" -o build/host/"$2".o
    g++ "${san[@]}" build/host/"$2".o build/host/kernel.o -lm -o build/host/"$2"
}
host_app firmware/src/swara.c fm1
host_app "$src/tests/guard.c" guard
build/host/guard
for script in smoke owners voice dual classic; do
    build/host/fm1 build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
build/host/fm1 build/host/default > "$ev/default-host.log"
FM_SMOKE_LOG="$ev/smoke-host.log" python3 "$src/tests/check_smoke.py"
for take in default smoke owners voice dual; do
    cmp "build/host/$take.wav" "$FM_ROOT/out/f02/build/host/$take.wav"
    echo "F02 $take PCM identical"
done
host_app "$src/tests/classic_note53.c" n53
build/host/n53 build/host/n53-d.pcm |tee "$ev/n53.log"
host_app "$src/tests/classic_active.c" active
build/host/active |tee "$ev/active.log"
clang++ -O3 -std=c++14 -funsigned-char "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel-fast.o
# Inject a single stale mixer byte with no gate into both actual source trees.
for name in f03b f03d;do
    prev="$FM_ROOT/out/f03b"
    if [[ $name == f03d ]];then prev="$out";fi
    args=(-O3 -funsigned-char -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DFM_VOICE_TEST -I"$prev/firmware/hal" -I"$prev/firmware/src" -I"$prev/firmware/gen")
    if [[ $name == f03d ]];then args+=(-DSWARA_F03_COMPACT -DSWARA_F03_PREVIEW);fi
    clang "${args[@]}" -c "$src/tests/classic_admission.c" -o "build/host/admission-$name.o"
    clang++ -O3 "build/host/admission-$name.o" build/host/kernel-fast.o -lm -o "build/host/admission-$name"
    "build/host/admission-$name" |tee "$ev/admission-$name.log"
done
# Keep the original full-phase control and its existing regression gates.
for program in fm1 active;do
    file=firmware/src/swara.c
    if [[ $program == active ]];then file="$src/tests/classic_active.c";fi
    clang -O3 -funsigned-char "${flags[@]}" -USWARA_F03_COMPACT -USWARA_F03_PREVIEW -c "$file" -o build/host/"$program"-control.o
    clang++ -O3 build/host/"$program"-control.o build/host/kernel-fast.o -lm -o build/host/"$program"-control
done
# Reproduce C in a separate TU using its original Classic header.
prev="$FM_ROOT/out/f03c"
for program in active n53;do
    file="$src/tests/classic_active.c"
    if [[ $program == n53 ]];then file="$src/tests/classic_note53.c";fi
    clang -O3 -funsigned-char -DDINGHY_HOST -DSWARA_F02 -DSWARA_F03 -DSWARA_F03_COMPACT -DFM_VOICE_TEST -I"$prev/firmware/hal" -I"$prev/firmware/src" -I"$prev/firmware/gen" -c "$file" -o "build/host/$program-c.o"
    clang++ -O3 "build/host/$program-c.o" build/host/kernel-fast.o -lm -o "build/host/$program-c"
done
build/host/n53-c build/host/n53-c.pcm |tee "$ev/n53-c.log"
build/host/active-c |tee "$ev/active-c.log"
grep -Fqx 'PASS 4096 callbacks peak 13131 hash 7859cf2b' "$ev/active-c.log"
build/host/active-control |tee "$ev/full-length-control.log"
grep -Fqx 'PASS 4096 callbacks peak 13131 hash c8457889' "$ev/full-length-control.log"
build/host/fm1-control build/host/control classic.events > "$ev/control-events.log"
cmp build/host/control.wav "$FM_ROOT/out/f03/build/host/classic.wav"
for program in fm1 active;do
    file=firmware/src/swara.c
    if [[ $program == active ]];then file="$src/tests/classic_active.c";fi
    clang -O3 -funsigned-char "${flags[@]}" -c "$file" -o build/host/"$program"-fast.o
    clang++ -O3 build/host/"$program"-fast.o build/host/kernel-fast.o -lm -o build/host/"$program"-fast
done
build/host/fm1-fast build/host/second classic.events > "$ev/second.log"
cmp build/host/{classic,second}.wav
build/host/active-fast |tee "$ev/optimized.log"
diff <(head -2 "$ev/active.log") <(head -2 "$ev/optimized.log")
echo "PASS optimized Clang unsigned-char vs sanitized GCC event render and stress"
build/host/classic-compare "$FM_ROOT/out/f02/compare.bin" measurements.bin upper.bin
cmp measurements.bin "$FM_ROOT/out/f03d/san.bin"
cmp upper.bin "$FM_ROOT/out/f03d/san-upper.bin"
grep -Fqx 'PASS 4096 callbacks peak 13131 hash dbf53375' "$ev/active.log"
python3 "$src/tests/classic_stress.py" |tee "$ev/strong-feedback.log"
python3 "$src/tests/measure_classic.py" |tee "$ev/measure.log"
{ echo '20 btn 6'; echo '36 enc 1 3'; echo '54 enc 0 1'; echo '72 enc 2 -33'; echo '90 enc 3 21'; echo '108 enc 1 -3'; tail -n +2 "$FM_ROOT/F02-review/Audio/audition.events" |awk '{$1+=150;print}'; } > "$ev/classic-music.events"
build/host/fm1-fast build/host/music "$ev/classic-music.events" > "$ev/music.log"
build/host/fm1-control build/host/control-music "$ev/classic-music.events" > "$ev/control-music.log"
cmp build/host/control-music.wav "$FM_ROOT/out/f03/build/host/music.wav"
cp build/host/music.wav "$ev/Classic-Audition.wav"
sha256sum measurements.bin classic_rom.h build/host/classic.wav
if [[ ${1:-} == replay ]];then
    for f in build/{SWARA-FM-CLASSIC-F03-D.fwsc,dinghy.bin,loader/ota.bin,host/classic.wav,host/music.wav} classic_rom.h classic_pairs.inc measurements.bin upper.bin upper-c.bin build/host/n53-{c,d}.pcm;do
        cmp "$f" "$FM_ROOT/out/f03d/$f"
    done
    for f in "$ev/"{*.csv,*.wav,classic-music.events};do
        cmp "$f" "$FM_ROOT/evidence-f03d/${f##*/}"
    done
    echo "PASS F03-D archived source replay of app, package, loader, ROM, host PCM and measurements"
fi
