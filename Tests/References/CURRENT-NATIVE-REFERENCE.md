# Current native reference contract

## Linux

The authenticated package is
`native-current-be3e54b8cd2f3048ed3f14795db9715fd2deb1471d026c768b8ed360d2485264.json`.
Its SHA-256 and policy `linux-current-phase3-v2` are pinned independently in
`scripts/ci/current_reference.py`. Acquisition copies approved data; it never
executes a candidate to generate expected audio. Checksums alone cannot approve
changed or resealed reference records.

The full scope is `full-native-66` with exactly four native executable identities:

- SwaraXTAudioParityTests: 8 Classic cases (FX-Off host-blocker bypass).
- SwaraXTDspFxIntegratedExactParityTests: 22 integrated cases.
- SwaraXTHostSrcExactParityTests: 30 Host SRC cases.
- SwaraXTDualSvfHeadlessTests: 6 Dual SVF v03 cases.

The focused-current-audio-30 scope remains the first two identities only. A
focused success cannot pass the full gate. Version 2 explicitly replaces the
old GUI-bearing Dual identity; executables are never renamed or aliased in
manifests. Tests/Filter/DualSvfSection2TestsMain.cpp remains available for future
authorized GUI qualification. Historical Paper/Eagle Dual goldens remain sealed
under DualSvfCurrentLinuxGoldens.h / DualSvfCurrentLinuxProvenance.json.

### Classic FX-Off

`CurrentAudioGoldens.h` holds separate tables for unconditional host blocking
(`kClassicHostDcBlocked`) and the FX-Off bypass (`kClassic`).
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
`windows-current-94ac49e327fc087572b49586dd563a0a02105ac7bad822741f264e87ee0da3a3.json`,
pinned in `scripts/ci/windows_current_reference.py`, scope `full-native-66`.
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

## Trust boundary

Changing any package/pin requires independently justified reference qualification.
A newly rendered buffer alone is insufficient. Negative controls reject fixture
mutations, golden substitutions, historical mixer output, sanitizer diagnostics
and scope drift.
