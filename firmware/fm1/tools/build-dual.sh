#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
src=$PWD
out="$FM_ROOT/out/f02"
ev="$FM_ROOT/evidence-f02"
if [[ ${1:-} == replay ]]; then
    out="$FM_ROOT/out/f02-replay"
    ev="$FM_ROOT/evidence-f02/replay"
elif [[ $# != 0 ]]; then exit 2; fi
mkdir -p "$out/build/host" "$ev"
test "$(git -C "$FM_ROOT/SWARAXT" rev-parse HEAD:Source)" = 9074fc89fe54b4e940b059bfd0047de48d0e00be
git -C "$FM_ROOT/SWARAXT" diff --quiet 3c9300fed91e7fbb50b305d61193d1eb8bb6f0e5 -- . ':(exclude)firmware/fm1'
sha256sum -c "$FM_ROOT/evidence/compiler.sha256"
for n in c d;do (cd "$FM_ROOT/recovery-f01$n" && sha256sum -c SHA256SUMS);done
(cd "$FM_ROOT/out/captures" && sha256sum -c "$FM_ROOT/evidence/reference-captures.sha256") > "$ev/reference.log"
cmake -S host -B "$out/host" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFM_DUAL_DIR="$out" -DFM_TABLES_DIR="$out"
python3 tools/dual_source.py "$out"
python3 tools/voice_tables.py "$out/host" "$out/swara_tables.h" "$out/dual_tables.h"
cp -R platform/. "$out/"
cp ui/navigation.h device/* dsp/* "$out/"{swara_tables.h,dual_tables.h,trim_table.h,integer_osc.hpp,integer_mix.hpp} "$out/firmware/src/"
cp tests/{smoke,owners,voice,dual}.events "$out/"
cmake --build "$out/host" -j 3
ctest --test-dir "$out/host" --no-tests=error --output-on-failure
cd "$out"
host/compare_voice
host/osc_sweep |tee "$ev/osc.log"
host/dual_compare compare.bin dual.pcm |tee "$ev/dual.log"
flags=(-Wall -Wextra -Wno-unused-function -DDINGHY_HOST -DSWARA_F02 -DFM_VOICE_TEST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
g++ -std=c++14 "${san[@]}" "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel.o
host_app(){
    gcc "${san[@]}" "${flags[@]}" -c "$1" -o build/host/"$2".o
    g++ "${san[@]}" build/host/"$2".o build/host/kernel.o -lm -o build/host/"$2"
}
host_app firmware/src/swara.c fm1
host_app "$src/tests/guard.c" guard
build/host/guard
for script in smoke owners voice dual; do
    build/host/fm1 build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
build/host/fm1 build/host/default > "$ev/default-host.log"
FM_SMOKE_LOG="$ev/smoke-host.log" python3 "$src/tests/check_smoke.py"
for take in default smoke owners voice; do
    cmp "build/host/$take.wav" "$FM_ROOT/out/f01d/build/host/$take.wav"
    echo "F01-D $take PCM identical"
done
: > "$ev/commands.jsonl"
PYTHONPATH="$FM_ROOT/evidence/trace" FM_COMMAND_LOG="$ev/commands.jsonl" sh build.sh --board fm1 --dual
for f in build/dinghy build/loader/loader; do
    "$JIELI_TOOLCHAIN/common/bin/objdump" -h -t "$f.elf" > "$f.map"
done
cmp build/loader/ota.bin "$FM_ROOT/out/f01d/build/loader/ota.bin"
sha256sum build/{*.fwsc,dinghy.bin,loader/ota.bin}
test "$(git -C "$FM_ROOT/refs/mflasher" rev-parse HEAD)" = 8fbece7348d758ac284325eed455781675ac95ff
git -C "$FM_ROOT/refs/mflasher" diff --quiet HEAD -- web/lib
python3 "$src/tests/check_voice_target.py" --dual |tee "$ev/target.log"
node "$src/tests/check-package.mjs" --dual "${1:+--replay}" |tee "$ev/package.json"
export MPLCONFIGDIR="$FM_ROOT/cache/matplotlib" OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 FM_EVIDENCE="$ev"
host_app "$src/tests/dual_stress.c" stress
build/host/stress > "$ev/sanitized.csv" 2> "$ev/stress.log" || { cat "$ev/stress.log"; exit 1; }
cat "$ev/stress.log"
clang++ -O3 -std=c++14 -funsigned-char "${flags[@]}" -c firmware/src/dual.cpp -o build/host/kernel-fast.o
for program in fm1 stress;do
    file=firmware/src/swara.c
    if [[ $program == stress ]];then file="$src/tests/dual_stress.c";fi
    clang -O3 -funsigned-char "${flags[@]}" -c "$file" -o build/host/"$program"-fast.o
    clang++ -O3 build/host/"$program"-fast.o build/host/kernel-fast.o -lm -o build/host/"$program"-fast
done
build/host/fm1-fast build/host/clang-dual dual.events > "$ev/clang-host.log"
cmp build/host/{dual,clang-dual}.wav
build/host/stress-fast > "$ev/host-timing.csv"
diff <(cut -d, -f1-4 "$ev/sanitized.csv") <(cut -d, -f1-4 "$ev/host-timing.csv")
echo "PASS Clang unsigned-char vs sanitized GCC dual panel PCM and 60 workload measurements"
python3 "$src/tests/analyse_dual.py" |tee "$ev/compare.log"
mkdir -p pitch
gcc "${san[@]}" "${flags[@]}" "$src/tests/native.c" -lm -o build/host/native
(cd pitch && ../build/host/native && cmp pitch.pcm "$FM_ROOT/out/f01d/pitch.pcm" && cmp steps.csv "$FM_ROOT/out/f01d/steps.csv")
host_app "$src/tests/dual_baseline.c" baseline
build/host/baseline
python3 "$src/tests/check_dual_baseline.py" |tee "$ev/legacy.log"
cmp f02-pitch.pcm "$FM_ROOT/out/f01d/pitch.pcm"
if [[ ${1:-} == replay ]];then
    for f in build/{SWARA-FM-DUAL-F02.fwsc,dinghy.bin,loader/ota.bin,host/dual.wav} integer_osc.hpp integer_mix.hpp {swara,dual}_tables.h trim_table.h dual.pcm compare.bin f02-legacy.bin f02-pitch.pcm;do
        cmp "$f" "$FM_ROOT/out/f02/$f"
    done
    echo "PASS clean replay package, loader, app, kernels, tables and audio"
fi
