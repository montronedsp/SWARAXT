# CLEAN reachability inventory

This inventory anchors decisions to the source-equivalent post-PR #58 GCC Release graph and the current main source tree. The production and test sources and native CMake inputs are identical at `3efbf61f51794b408bcda9414c8fee02d1e12fa2` and `175739c671859b84334a47845748b960058ba6f6`. [Baseline admission](CLEAN_ARCHITECTURAL_CONSOLIDATION.md)

## Target and include boundaries

| Target or path | Generated, imported or conditional dependency | Ownership |
| --- | --- | --- |
| `SwaraXT` shared code and `SwaraXT_VST3` | Adapted `shruthi/voice.cc` compiles with `SWARAXT_USE_AVRLIB_HD_VOICE=1`. Compiler dependencies include the adapted Classic LFSR, HD LFSR and oscillator, host `avrlib/op.h` and host `avr/pgmspace.h`. | Shipping voice and compatibility boundary. |
| `SwaraXTTestProduction_*` and source-specialized console tests | Test compile definitions vary. CMake groups only equivalent options, includes and definitions. Inspect each group before changing a private accessor, diagnostic hook or class layout. | Production consumers plus test variations. |
| `AvrlibHdClassicVoiceObj`, `SwaraXTTests` | Compile the other branch of adapted `voice.cc`, with the HD voice macro absent. The Classic library serves independent modulation and voice parity. | Retain the live oracle, its layout and independently maintained arithmetic. |
| `AvrlibHdClassicOscObj`, `SwaraXTTests`, `SwaraXTCorrectnessTests` | Adapted `oscillator.cc` is compiled under both Classic and HD test-target configurations. Include adapters and the direct test source determine the selected oscillator header. | Retain the Classic oscillator oracle. Confirm actual preprocessor paths before moving a header. |
| `SwaraBoardReference` | CMake reads pinned upstream `dsp/fx_engine.cc` and writes the build-local `reference/fx_engine.cc`. Ninja dependencies show it resolves `avrlib/op.h` to `Tests/DspBoard/Reference/avrlib/op.h` before the shared primitives. MSVC also force-includes `swaraxt/shruthi_host.h`, verified through the prior clang-cl include trace. | Both signed-by-unsigned multiply helpers belong to the reference adapter. Retain the overlay and the independent exact board comparison. |
| `AvrlibHdUnitTests` | Constructs `NormRandom` and calls `Phase::Step`, including boundary inputs. | Test-only consumers govern both declarations. Keep the established RNG header and test lineage. |
| `AvrlibHdEnvLfoTests`, `AvrlibHdEnvLfoParityTests`, `AvrlibHdModMatrixTests`, `AvrlibHdModMatrixParityTests` | Standalone HD LFO and modulation helpers are exercised independently. The shipping firmware uses its integrated HD voice and adapted firmware LFO paths. | Preserve distinct test implementations and source coverage separation. |
| `SwaraXTSequenceNotificationTests` and `SwaraXTScaleSequencerTests` | Tests read `notifyStatsForTests`; the latter also calls `holdWriteForTest`. The same header is used in plugin build variants. | Both targets enable the notification instrumentation. Scale Sequencer also enables the snapshot instrumentation for its held-writer test. The CMake production-object sharing signature keeps the complete definitions aligned. |
| `SequenceSnapshotTests`, `ArpAutomationRaceTests`, restore tests, publication stress | Test hooks stop after read admission, during a write, on contention or before commit. Some fixture defaults and wrapper files are selected through CMake options. | Preserve hook placement and the ability to assert no partial visit or stale ownership. |
| AVR `strlen_P` | Found its host declaration and implementation. No caller surfaced in maintained production, tests, pinned firmware or the generated board overlay. | Removed the host wrapper. The generated reference translation unit and generated headers contain no reference to the function. MSVC selects the same generated board source and adds its host forced include. Native Windows qualification verifies that path. |

The Linux Release database and actual Ninja dependency outputs establish which paths were seen on the local build. The native Windows build and its reference targets are required to confirm the corresponding MSVC configurations. In Sonar coverage, the existing exact Classic object-directory handling preserves separate HD and Classic evidence.

## Deletion controls

1. Resolve every candidate's qualified name, macro conditions, include consumers and direct and indirect call sites. Trace template instantiations, callbacks, and access through test APIs.
2. Query both shipping and test-enabled compilation databases. Inspect evaluated compiler switches, forced includes, generated wrappers, imported dependency pins and include order. Preserve the original source path and generated output identity.
3. Use actual dependency traces where the corresponding target has built. A textual search for tracked callers misses copied, generated and conditionally compiled source.
4. Build real affected target variants and run their named assertions. A signature spelling shared by reference and production does not authorize one to substitute for the other.
5. Preserve golden files and checksum commitments. If a proposed relocation affects an authenticated source, retain the current layout until a separate, independently justified provenance migration is reviewed.
