# Current native reference contract

## Linux

The authenticated package is
`native-current-27d74bcc27caeacdfbb8044f01abd0256a6ab3ce43ead532192bdacb1ecf0176.json`.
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
`windows-current-c6e71ddafea080125b89e1775f39b29355764f159a113b8dfc7cc2c5415cea18.json`,
pinned in `scripts/ci/windows_current_reference.py`, scope `full-native-66`.
Compiler admission and JUCE identity remain separate from audio acceptance.

Historical packages (`native-current-4864fa1b…`, `…505aef6c…`, `…651826bf…`,
`…e4560ecede…`, `windows-current-00ed3f55…`, `…3023b0d7…`, `…a3f0e0f6…`,
`…fbecdcbc…`) stay in-tree as provenance and are never rewritten.

## Closed-VCA reconciliation

The current packages admit the Original renderer fingerprints from main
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

## Trust boundary

Changing any package/pin requires independently justified reference qualification.
A newly rendered buffer alone is insufficient. Negative controls reject fixture
mutations, golden substitutions, historical mixer output, sanitizer diagnostics
and scope drift.
