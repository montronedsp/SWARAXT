<!-- SPDX-FileCopyrightText: 2026 MontroneDSP -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# SWARA XT Free macOS engineering

The public source at the start of the port was `c3505ddced8a0069300451d9d25126d21239903e`.
The branch incorporates `c81b4e39d6a86f1c2eba797827924751c14b9f3c`, whose only
difference from that baseline was the portable Linux reference-inventory test.
The Pro engineering comparison used `c9e74a976ca0b00e2e2c4c6a377b87346810d566`.

Public main contains the 40 original built-ins and five Seq-160 factory
programs added in `a184a309`. Qualification covers all 45. The CMake product
version, bundle ID `com.MontroneDSP.SwaraXT`, AU `aumu:SwXT:MnTr`, both VST3
class IDs, public parameter layout, and Classic IR3109 processing remain the
authorities for this port.

## Selective engineering manifest

| Donor reference | Public paths | Change and qualification |
| --- | --- | --- |
| Pro CMake setup at `c9e74a9` | `CMakeLists.txt`, `cmake/Dependencies.cmake`, `cmake/StandaloneMidiCapacity.cmake`, `cmake/Juce901RestoreCompletion.cmake` | Enable Objective-C and Objective-C++, redirect the actual Apple MIDI and APVTS wrappers, and reuse Free's admitted APVTS patch and hashes. Verify the generated paths in compile commands. |
| Pro `scripts/macos/dependency_overlay.py` | `cmake/AppleJuceChannelType.cmake`, `scripts/macos/dependency_overlay.py`, `Tests/Apple/ChannelTypeContract.cpp` | Copy the JUCE module into the build, verify the input and output hashes and retain the unsigned-int ABI for discrete IDs 128–1023. Verify with the native channel contract and sanitizer matrix. |
| Pro `Source/Tuning/RealFromChars.h` and `third_party/fast_float/` | `Source/Tuning/RealFromChars.h`, `Source/Tuning/TuningTable.cpp`, `Source/Plugin/SwaraXtParameterLayout.cpp`, `third_party/fast_float/`, `THIRD_PARTY_NOTICES.md`, `REUSE.toml`, `scripts/macos/{ParserEquivalence,TuningParserCorpus}.cpp`, `scripts/macos/audit_from_chars.py`, `scripts/macos/cutoff/CutoffParameterTests.cpp` | Use vetted fast_float v8.2.5 only on macOS and the forced parser test path. Compare result codes, consumed bytes and successful output bits. Keep the destination unchanged on range errors. The portable cutoff contract exercises the existing host parameter. |
| Pro ARM64 arithmetic at `c9e74a9` | `Source/Engine/Filter/Circuit/Ir3109Pole.h`, `Source/Engine/SampleRate/{HostResampler.cpp,PolyphaseFirResampler.h}` | The three function bodies match the public equations. The only changes are function-local Apple Clang arm64 contraction guards. Verify both renderers, quality settings and the public sample references. |
| Pro platform tests at `c9e74a9` | `Tests/Apple/{CMakeLists.txt,PluginHost.cpp,Validator.cmake}`, `Tests/CMakeLists.txt`, `Tests/Qualification.cmake`, `Tests/avrlib_hd/UpperRegisterOscillatorTestsMain.cpp` | Exercise both plug-in wrappers, state, automation, buses, native latency and teardown. Reuse compatible test objects and the Darwin guard-page checks. MIDI and Mixer Out are exercised through the existing Free contracts. |
| Free showcase | `Source/Ui/{SwaraXtStartupShowcase.cpp,AppleShowcaseSession.h}`, `Tests/GuiSync/GuiIndexLayoutTestsMain.cpp`, `Tests/Apple/ShowcaseSession{Probe.cpp,Tests.mm}`, `Tests/Apple/ShowcaseScannerTests.cmake` | The Objective-C runtime holds an inert process-local class. The marker survives module unloading and is shared by AU and VST3 within a process. Separate Audio Unit hosting services have separate markers. Verify real unload/reload, countdown, early teardown, and wrapper editor behavior. |
| Free Classic and cross-platform tests | `Tests/Qualification/ClassicMatrixCapture.cpp`, `Tests/Apple/PublicContract.cpp`, `Tests/DspBoard/IntegrationTests.cpp`, `Tests/Sequencer/PlaybackRegressionTestsMain.cpp`, `scripts/ci/reference_fixture_admission.py` | Retain the existing PCM rows and add both renderers × three qualities × dry/effect coverage. Assert the current factory inventory. The Windows/Linux fixture gate reverses only the pinned parser include and call-site edit to admit the original layout bytes. Existing golden files are unchanged. |
| Pro macOS qualification and package mechanics | `scripts/macos/{ci,policy,gate,reference,processes,login_context,artifact_policy,pluginval_evidence,test_policy,local_manifest,package_release_candidate}.py`, `scripts/macos/requirements-frontend.txt`, `packaging/macos/{README.md,README.txt}`, `.github/workflows/macos-qualification{,-worker}.yml` | Reuse runner-owned work directories and process teardown. Admit the precise public checkout and toolchain, verify checksums and test evidence, and assemble unsigned QA packaging. The workflow depends on public repositories only. |

The JUCE pins remain `e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8` on macOS and
Windows and `3fb5cbc0340758596dac39f7c8de47d562b4896e` on Linux. Shruthi is
`56bfe78a27cd7430ab4531439d4efc2834353b17` with avrlib
`af7266e5b48ae20c0f83d4352c75c1068545cffc`. Build-local overlays leave
the upstream checkout pristine. The port contains no Pro DSP, parameter
inventory, presets, authorization code, or experimental Apple build settings.
The existing Free promotional artwork and explicit Discover action are retained.

## Local build and verification

Follow [BUILDING.md](../../BUILDING.md) to initialize the JUCE and Shruthi
checkouts. macOS additionally needs Python 3.9 or newer during CMake configuration.
The release preset builds AU, VST3 and Standalone with both slices.
For a native test tree choose `-DCMAKE_OSX_ARCHITECTURES=x86_64` or `arm64`,
enable `SWARA_BUILD_TESTS` and set both `SWARAXT_SHARE_TEST_JUCE` and
`SWARAXT_SHARE_TEST_PRODUCTION` to `ON`. Run GUI tests in an Aqua login session.
The qualification report records the compiler and actual compiled overlay files.

The original checkout failed with Apple Clang 15's missing floating-point
`std::from_chars`. Before porting the DSP guards and showcase, a compatibility-only
Intel build captured the original public Classic scenarios. The capture log
identified stale inventory assertions in the original harness. The original
raw bytes are kept as the Intel comparison authority for these scenarios.
The candidate reproduced all 97 scenarios byte for byte. Two runs of the
expanded 109-scenario capture agreed exactly. The public contract recorded 97
parameter IDs and the serialized state of all 45 factory programs.

The Intel run used macOS 13.7.8, Xcode 15.2 and SDK 14.2. All 22 focused checks
passed after the playback test was corrected to check the actual factory bank
boundaries. The suite covered the existing exact SRC and both FX reference
families, channel types, cutoff parsing, transactional state restore, guarded
oscillator memory, MIDI, factory programs, and editor and module lifecycles.
A separate test verified that auvaltool, AudioComponentRegistrar, a VST scanner
and a validator left the interactive editor free of the showcase.

The local portable harness passed 133 checks with 63 platform-specific skips.
The 256-row Scala corpus agreed exactly. A 71,602-input parser comparison used
the local LLVM 21 library and normalized its destination-write behavior on
out-of-range inputs to the standard contract. Successful output bits, parsed
length and error codes agreed. The Linux workflow also compares the portable
parser against the unmodified GCC standard-library parser. Both workflow files
passed actionlint and the public checkout passed REUSE.

The arm64 compiler probe on this Intel machine emitted `fmadd` for the
unguarded multiply-add and `fmul` plus `fadd` for the guarded version. The
numeric witness was zero with separate rounding and `0x1p-54` with fusion.
That demonstrates the rounding distinction. Native arm64 sample parity and
performance remain qualification requirements.

## Hosted qualification

The public workflow runs on explicit dispatch. Specify the full SHA matching
the selected workflow ref after review. Stage A runs portable source,
provenance, parser and artifact controls. Stage B checks the actual native
architecture and the macOS 15, Xcode 16.4 build 16F6, SDK 15.5, Python 3.12,
CMake 3.31.6 and Ninja 1.11.1.4 identities. GitHub lists Xcode 16.4 in both the
[Intel](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-Readme.md)
and [Arm](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-arm64-Readme.md)
runner images.

- **Preflight** checks controls and both native build environments.
- **Build** also seals and inventories the Universal AU, VST3 and Standalone.
- **Smoke** additionally checks the same Universal artefact on both native
  runners with the native host, auval, strictness-10 pluginval and the pinned
  Steinberg validator.
- **Focused** runs the selected native Release regressions and public captures
  on both architectures.
- **Full** requires Universal smoke, the native test inventory for Release,
  Debug, ASan/UBSan/vptr and TSan on both architectures, and the complete gate.
  Each native sanitizer build checks the matching Apple Clang runtime and
  its search path before CTest. The gate checks the recorded runtime for
  the AU, VST3, Standalone and native host. Release builds require system
  dependencies only.

```bash
gh workflow run macos-qualification.yml --repo montronedsp/SWARAXT \
  --ref main -f mode=preflight -f source_sha="$(git rev-parse origin/main)"
```

Jobs upload explicitly allowed evidence. The final gate reconstructs the scoped
requirements, binds every report to the source SHA and run, verifies the
Universal archive and each Mach-O slice, checks the exact CTest inventory and
public PCM evidence, and requires complete validator and instrumentation
evidence. Only the full mode can report `FULL_PASS`. The QA packaging routine
is described in [packaging/macos](../../packaging/macos/README.md).

The Windows and Linux native workflows, toolchain pins, REUSE and SonarQube
checks remain active. The archived Dual SVF fixture-control tests cover
historical evidence handling. They do not build Dual SVF or require it in the
public native test inventory. Native Windows and Linux qualification and
native Apple silicon execution remain separate follow-up runs.
