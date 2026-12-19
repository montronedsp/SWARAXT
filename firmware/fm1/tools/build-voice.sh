#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
src=$PWD
out="$FM_ROOT/out/f01d"
ev="$FM_ROOT/evidence-d"
if [[ ${1:-} == replay ]]; then
    out="$FM_ROOT/out/f01d-replay"
    ev="$FM_ROOT/evidence-d/replay"
elif [[ $# != 0 ]]; then exit 2; fi
mkdir -p "$out/build/host" "$ev"
sha256sum -c "$FM_ROOT/evidence/compiler.sha256"
: > "$ev/commands.jsonl"
(cd "$FM_ROOT/out/captures" && sha256sum -c "$FM_ROOT/evidence/reference-captures.sha256") > "$ev/reference.log"
cmake -S host -B "$out/native" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFM_TABLES_DIR="$out"
python3 tools/voice_tables.py "$out/native" "$out/swara_tables.h"
cp -R platform/. "$out/"
cp ui/navigation.h device/* dsp/swara.h "$out/swara_tables.h" "$out/firmware/src/"
cp tests/{smoke,owners,voice}.events "$out/"
cmake --build "$out/native" -j 3
ctest --test-dir "$out/native" --no-tests=error --output-on-failure
cd "$out"
native/compare_voice
flags=(-Wall -Wextra -Wno-unused-function -DDINGHY_HOST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen)
san=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
gcc "${san[@]}" "${flags[@]}" "$src/tests/native.c" -lm -o build/host/native
build/host/native
gcc "${san[@]}" "${flags[@]}" firmware/src/swara.c -o build/host/fm1
for script in smoke owners voice; do
    build/host/fm1 build/host/"$script" "$script.events" > "$ev/$script-host.log"
done
build/host/fm1 build/host/default > "$ev/default-host.log"
gcc "${san[@]}" "${flags[@]}" -DFM_VOICE_TEST "$src/tests/guard.c" -o build/host/guard
build/host/guard
FM_SMOKE_LOG="$ev/smoke-host.log" python3 "$src/tests/check_smoke.py"
export PYTHONPATH="$FM_ROOT/evidence/trace"
export FM_COMMAND_LOG="$ev/commands.jsonl"
sh build.sh --board fm1 --voice
for f in build/dinghy build/loader/loader; do
    "$JIELI_TOOLCHAIN/common/bin/objdump" -h -t "$f.elf" > "$f.map"
done
cmp build/loader/ota.bin "$FM_ROOT/out/f01c/build/loader/ota.bin"
sha256sum build/{*.fwsc,dinghy.bin,loader/ota.bin}
gcc "${san[@]}" "${flags[@]}" "$src/tests/dynamics.c" -lm -o build/host/dynamics
build/host/dynamics | tee "$ev/dynamics.log"
gcc -O3 "${flags[@]}" "$src/tests/dynamics.c" -lm -o build/host/bench
build/host/bench bench | tee "$ev/callback.log"
clang -O2 -funsigned-char "${flags[@]}" "$src/tests/native.c" -lm -o build/host/second
mkdir -p second
(cd second && ../build/host/second)
for f in raw-*.bin output.pcm pitch.pcm steps.csv; do cmp "$f" "second/$f"; done
echo "PASS Clang unsigned-char vs sanitized GCC native, trace, pitch and 44.1 kHz PCM"
python3 "$src/tests/check_voice_target.py" | tee "$ev/target.log"
export MPLCONFIGDIR="$FM_ROOT/cache/matplotlib" FM_EVIDENCE="$ev" OPENBLAS_NUM_THREADS=1
python3 "$src/tests/measure_voice.py" | tee "$ev/measure.log"
if [[ ${1:-} == replay ]]; then
    for f in build/SWARA-FM-SAW-F01-D.fwsc build/loader/ota.bin build/dinghy.bin output.pcm pitch.pcm swara_tables.h; do
        cmp "$f" "$FM_ROOT/out/f01d/$f"
    done
    echo "PASS clean replay package, loader, app, native tables and PCM"
fi
test "$(git -C "$FM_ROOT/refs/mflasher" rev-parse HEAD)" = 8fbece7348d758ac284325eed455781675ac95ff
git -C "$FM_ROOT/refs/mflasher" diff --exit-code HEAD -- web/lib/formats.js
node "$src/tests/check-package.mjs" --voice |tee "$ev/package.json"
