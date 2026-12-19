#!/bin/bash
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
dir="$FM_ROOT/out/preview"
mkdir -p "$dir"
python3 tools/font.py > "$dir/glyphs.h"
gcc -std=c11 -O2 -Wall -Wextra -Werror -fPIC -shared -I"$dir" ui/render.c -o "$dir/panel.so"
clang --target=wasm32 -O2 -nostdlib -fno-builtin -Wl,--no-entry -Wl,--export-all -Wl,--export-memory -I"$dir" ui/render.c -o "$dir/panel.wasm"
python3 tools/screens.py "$dir"
gcc -O1 -g -std=c11 -fsanitize=address,undefined -fno-sanitize-recover=all -Iui -I"$dir" tests/panel.c -o "$dir/test"
"$dir/test"
node tests/panel.cjs "$dir/SWARA-FM1.html" > "$dir/browser.rgb565"
cmp "$dir/native.rgb565" "$dir/browser.rgb565"
echo 'PASS host vs WASM RGB565'
