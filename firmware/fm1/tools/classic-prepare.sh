#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
mountpoint -q "${FM_BUILD_MOUNT:?Set FM_BUILD_MOUNT to the dedicated build mount}"
test -d "$FM_ROOT"
case "$(realpath "$FM_ROOT")" in "$(realpath "$FM_BUILD_MOUNT")"/*) ;; *) exit 2 ;; esac
test -w "$TMPDIR" && test "$TMPDIR" = "$FM_ROOT/tmp"
(cd "$FM_ROOT/recovery-f02" && sha256sum -c SHA256SUMS)
test "$(git -C "$FM_ROOT/SWARAXT" rev-parse HEAD:Source)" = 9074fc89fe54b4e940b059bfd0047de48d0e00be
git -C "$FM_ROOT/SWARAXT" diff --quiet 3c9300fed91e7fbb50b305d61193d1eb8bb6f0e5 -- . ':(exclude)firmware/fm1'
mkdir -p "$out/build/host" "$ev"
(cd ../../Source/Engine/Filter && sha256sum -c - <<'PIN'
d31b79a6c338f8df42ca81903fc21f680eca7197d26f865f6596ec5c80e381a8  Circuit/Ir3109BoardCore.h
0d349126d3bb86eb9b3f34db31691f9f158000f314f9e85d4a50f63017f80101  Circuit/Ir3109Pole.h
dce6e5e767dda48df124201d8395e0c7c696b6d7f4852460d2a049435c03b10f  Circuit/Ir3109Types.h
f388c18c100ec92e7e45f94961e78f57008370aa7ad1fed42ad3b61a77a27195  SwaraXtFilter.h
72133b1222d5675c59fddb1af5a6893d69f1fa6d16ac13c65a4b2916339b1d79  FilterRateConverter.h
PIN
)
sed -e 's/^#cmakedefine \([A-Za-z0-9_]*\) 1/\/\* #undef \1 *\//' ../../cmake/RateConversionConfig.h.in > "$out/RateConversionConfig.h"
ref=(-std=c++17 -ffp-contract=off -I../../Source -Idsp -I"$out")
g++ -O2 "${ref[@]}" host/classic_rom.cpp -o "$out/build/host/classic-rom"
"$out/build/host/classic-rom" > "$out/classic_rom.h"
sha256sum "$out/classic_rom.h"
