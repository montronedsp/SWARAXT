# Current native reference contract

## Linux

The authenticated package is
`native-current-79e614f06b5001c0ea163de520178f008a8e1dcbf8d43ba145f22076060df7b1.json`.
Its SHA-256 and policy `linux-current-phase3-v2` are pinned independently in
`scripts/ci/current_reference.py`. Acquisition copies approved data; it never
executes a candidate to generate expected audio. Checksums alone cannot approve
changed or resealed reference records.

The active public scope is `full-classic-60` with three native executables:

- SwaraXTAudioParityTests: 8 Classic cases (FX-Off host-blocker bypass).
- SwaraXTDspFxIntegratedExactParityTests: 22 integrated cases.
- SwaraXTHostSrcExactParityTests: 30 Host SRC cases.

The authenticated package retains the six archived Dual SVF v03 cases as part
of the original `full-native-66` scope. The historical Dual test sources,
fixtures and ARITH/CLEAN extended captures can be reproduced from the
[pre-retirement tree](https://github.com/montronedsp/SWARAXT/tree/850d36db37c859b15b490e7b18a8daf740a0f951).
The focused-current-audio-30 scope remains the first two identities only.
A focused success cannot pass the full gate.

### Classic FX-Off

`CurrentAudioGoldens.h` holds separate tables for unconditional host blocking
(`kClassicHostDcBlocked`) and the FX-Off bypass (`kClassic`).
Production Variant D selects the admitted tables in `SelectedAudioGoldens.h`.
ClassicDcDifferentialTests replay both paths. The original bypass migration is
`3048e172ff35707dd6907cae737b663c42a25455`. The v1.4.0 tag retains those
pre-FW-VCA values, and `CurrentAudioReferenceProvenance.json` retains the
Phase 3 blocked authority.

### Dual SVF v03

The headless contract retains six unique v03 cases. The matched Windows
comparison and four existing Linux GCC/Clang captures corroborate the FW-VCA
host and pre-delay fingerprints. `DualSvfV03WindowsProvenance.json` records the
pre-FW-VCA v03 admission. The older Paper/Eagle tables remain sealed under
`DualSvfCurrentLinuxGoldens.h` and `DualSvfCurrentLinuxProvenance.json`.

## Windows

The authenticated package is
`windows-current-2f7de9979b0f32c78b563dd440d53102d3fdffb1dfbcca09a3b0bbba984c76f7.json`,
pinned in `scripts/ci/windows_current_reference.py`. The current public gate
applies `full-classic-60` to that sealed package.
Compiler admission and JUCE identity remain separate from audio acceptance.

Historical packages (`native-current-4864fa1b…`, `…505aef6c…`, `…651826bf…`,
`…e4560ecede…`, `windows-current-00ed3f55…`, `…3023b0d7…`, `…a3f0e0f6…`,
`…fbecdcbc…`) stay in-tree as provenance and are never rewritten.

## Closed-VCA reconciliation

The preceding packages admitted the Original renderer fingerprints from main
`5114540eef538453aea10a7162d5543c894a9835`. The matched Windows x64 Release
comparison used MSVC 19.44.35222, JUCE 9.0.1 and the same seven audio fixtures at
v1.4.0, main and candidate `ecf81f5c27149f47b5499901ab7497567bd57b7b`.
The historical run matched the sealed values. All 82 candidate observations
matched main. The Classic DC replay had zero bit or stage-application
mismatches. Dual timing replay, headless repeats and the existing numerical
assertions remained in force.

The closed-VCA guards introduced on main preserve oscillator advancement
and skip the mixer transaction while the VCA is closed. That change accounts
for the different fingerprints. Seven Classic host, 21 integrated FX and six
Dual host cases change in the packages. The blocked Classic and native Dual
timing fingerprints use the same matched evidence. Silence, the integrated
sequencer ring case and all 30 SRC cases retain their previous values. The
older packages and the v1.4.0 source retain the earlier authority and raw
provenance.

The existing four Linux GCC and Clang Release/Debug outputs corroborate the
Classic/DC and Dual values. Hosted Linux integrated FX must still corroborate
the independently observed main values.

## Variant D and R02 reconciliation

The native GCC, Clang and MSVC comparison reproduced all 66 sealed historical
fingerprints and matched them again with the historical converter and lifecycle
on the R02 source. Only the switch to Variant D changes fingerprints in this
scope. Seven Classic, 21 integrated FX and six Dual cases change. All 30 host
SRC cases are unchanged. The former, full-continuous and optimized R02
lifecycles agree on all 66 Variant D cases. All three native production captures
pass the independent assertions. The Original renderer remains the sealed
reference renderer. The separate 48-scene audition comparison covers Original
and HD.

The preceding Linux and Windows packages remain available by their original
digests. The [native comparison run](https://github.com/montronedsp/SWARAXT/actions/runs/47919830526)
retains compiler identities, exact source trees and diagnostic evidence.

## IR3109 pole saturation

The [native comparison](../../docs/IR3109_POLE_SATURATION.md) records the
seven new Classic and 20 new integrated FX fingerprints, plus the separate
continuous-blocker replay. Silence, the other integrated cases, all 30 host
SRC cases and the six archived Dual SVF cases retain their recorded values.
The two former packages remain available by their original digests. The
reference admission checks still require exact output.

## Trust boundary

Changing any package/pin requires independently justified reference qualification.
A newly rendered buffer alone is insufficient. Negative controls reject fixture
mutations, golden substitutions, historical mixer output, sanitizer diagnostics
and scope drift.
