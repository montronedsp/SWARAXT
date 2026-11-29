# ARITH compiler diagnostics

## Initial two-unit replay

The baseline is main commit `5ea04adbca92503e76df60cbc17000aa80af91e3`, tree `77dbb03debb8bd25973135c49783fe94439c684d`. The original optional C++17 Linux Release inventory contained 542 GCC and 416 Clang observations across all scanned source categories. First-party production accounted for 78 GCC and 85 Clang observations. Two production translation units contained every observation targeted in the initial correction. Both were replayed with the same compiler, definitions, include paths, optimization and supported warning switches before and after the patch.

| Compiler | Targeted before | Targeted after | All first-party observations in the two units, before | After |
|---|---:|---:|---:|---:|
| GCC 15.1.1 | 34 | 0 | 68 | 34 |
| Clang 20.1.8 | 33 | 0 | 70 | 37 |

The 33 source locations for the debug-tap and idle-test switches account for 66 observations. Their numeric guards now handle an absent definition explicitly. A switch defined as zero still disables the guarded operation. Existing presence-sensitive checks retain their distinct meaning. GCC also diagnosed the mixed signed/unsigned subtraction in the host ring. Its free capacity is now the 511 usable positions minus the readable count. A public-API test enumerated all 262,144 read/write cursor pairs with empty, full and wraparound cases. [Host ring](../../Source/Engine/ShruthiPort/host/audio_out.cc) · [Engine feature guards](../../Source/Engine/SwaraXtEngine.cpp)

## Compiler policy

MSVC retains /W4, /permissive- and /WX on targets enrolled in warnings-as-errors. GCC and Clang retain -Wall, -Wextra and -Wpedantic. Enrolled C++ targets also treat a missing value return as an error. Existing warning-clean standalone targets keep full -Werror. Mixed first-party and imported firmware targets share upstream translation units and headers. The optional conversion, promotion, exact-comparison and undefined-macro diagnostics remain review inputs. [Target policy](../../cmake/CompilerWarnings.cmake)

## Full matched syntax-only inventory

The same 46 compilation database entries and supported investigative switches were replayed with GCC 15.1.1 and Clang 20.1.8 on Linux x86-64. Every compilation completed on both revisions. A count is a distinct file, line, column, option and compiler message across those entries. The R2 column is commit `a6f03fbc218c0d44f8b8c5e639052c486b74a52d`. The original two-unit first-party subset falls from 34 to 31 GCC observations and from 37 to 31 Clang observations in R3.

| Source scope | GCC main | GCC R2 | GCC R3 | Clang main | Clang R2 | Clang R3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Project production outside the adapted firmware groups | 78 | 44 | 34 | 85 | 52 | 40 |
| Adapted firmware | 117 | 117 | 72 | 39 | 39 | 2 |
| Adapted avrlib and avrlib_hd | 68 | 68 | 34 | 23 | 23 | 7 |
| Project tests and tools | 6 | 6 | 6 | 5 | 5 | 5 |
| JUCE / SDK | 233 | 233 | 233 | 234 | 234 | 234 |
| Pristine imported firmware | 14 | 14 | 14 | 6 | 6 | 6 |
| Build-generated | 26 | 26 | 26 | 24 | 24 | 24 |
| **All observations** | **542** | **508** | **419** | **416** | **383** | **318** |

The R3 changes remove 89 GCC and 65 Clang observations in maintained production and adapted code. The two compiler totals count some of the same expressions. The shared causes are integer register promotions, signed high-word extraction, signed-byte decoding, implicit conversion of MIDI or patch fields, feature guards and unused constants.

**Retained diagnostics.** The 34 GCC observations in the first row comprise 33 exact floating comparisons and one parameter-parser promotion. The 40 Clang observations comprise 21 exact floating comparisons and 19 promotions. Exact equality detects constant sample history, cache changes, silence, equal tuning candidates or an exact control position. The remaining promotions carry existing float values into a double API, calculation, diagnostic field or JUCE state property. The source checksum of the parameter parser belongs to both native reference packages.

The remaining adapted-source diagnostics concentrate on AVR-sized phase and byte registers, bounded arpeggiator and resource indices, table offset arithmetic, and the default arms of analytic oscillator dispatch. The sum of two halved mixer bytes, for example, cannot exceed 254. Some included implementations, such as the standalone HD modulation matrix and Classic oscillator oracle, have no shipping call through the HD voice. The parity test compares exact samples and uses promoted variadic arguments to describe failures. No warning threshold, compiler switch or suppression changed.

**Permanent shipping policy.** In addition to the project's compiler policy, the shared-code target inherits JUCE's recommended warning flags. These include signedness, enum dispatch and exact floating comparisons. Some warnings therefore appear in both inventories. The R2 native Release builds emitted 72 distinct GCC and 78 distinct Clang warnings under `Source/` across the shipping shared-code and VST3 targets. These figures come from the native build logs, grouped by file, line and message. The draft PR records the corresponding final native measurements. [Production target](../../CMakeLists.txt) · [Compiler policy](../../cmake/CompilerWarnings.cmake)

## CLEAN follow-up from main

The CLEAN baseline is `5745b31336f687712d590abaeed3effee8bbda15`. Its production and test source trees match the final ARITH inventory. The optional replay used the same 46 Release compilation database entries, include paths, definitions, C++17 mode, compiler versions and supported investigative flags. The shipping-policy replay used the 38 in-checkout shared-code entries, including imported translation units, and the project plus pinned JUCE flags for each compiler. Counts below cover diagnostics attributed to maintained production or adapted source. An observation can appear under both policies or in both compilers.

| Linux x86-64 syntax-only measurement | GCC 15.1.1 before | GCC after | Clang 20.1.8 before | Clang after |
| --- | ---: | ---: | ---: | ---: |
| Permanent shipping warning policy | 41 | 33 | 29 | 23 |
| Optional ARITH scan, first-party production | 34 | 34 | 40 | 22 |
| Optional ARITH scan, adapted firmware | 72 | 22 | 2 | 1 |
| Optional ARITH scan, adapted avrlib and avrlib_hd | 34 | 15 | 7 | 2 |
| **Optional ARITH scan, total maintained** | **140** | **71** | **49** | **25** |

The hosted ARITH Release reference logged 40 GCC and 30 Clang warnings under `Source/` on its native toolchains. Hosted counts use distinct file, line and message in actual build logs. The final CLEAN qualification will measure the native candidate with the same gates. [ARITH native Linux run](https://github.com/montronedsp/SWARAXT/actions/runs/46265242082)

### Disposition

- **Permanent policy.** GCC retains 33 exact floating comparisons. Clang retains 21 exact comparisons and two conversions from the random engine's unsigned output to float in `NormRandom`. Exact tests implement filter-control change detection, silence and constant-history decisions, tuning ties, and UI endpoints. The random conversions implement the existing float distribution. The extended comparison authenticates both RNG headers against its baseline. All 56 remaining local shipping-policy observations have a disposition. [HD random source](../../Source/Engine/ShruthiPort/include_first/avrlib_hd/random.h) · [Extended comparison](../../scripts/ci/run-arith-differential.sh)
- **Optional floating diagnostics.** All 54 first-party exact-comparison observations remain. GCC also reports an exact predicate in the separately tested HD float helper. Two of the original 20 first-party float promotions remain, one per compiler on the same parameter-parser expression. Both native reference packages authenticate that file. All other affected API boundaries preserve the float value and its original point of widening to double. [Parameter parser](../../Source/Plugin/SwaraXtParameterLayout.cpp) · [Current render provenance](../../Tests/References/CurrentAudioReferenceProvenance.json)
- **Optional register and indexing diagnostics.** GCC still reports 27 arithmetic-conversion and nine conversion observations. These cover byte gain doubling and attack clamping in the HD voice, the seven-bit controller scale, clock/gate counters, the bounded allocator index, one-shot LFO output, the original LFSR and the random-to-float conversions. Classic oscillator, suboscillator and transient code and the separately tested HD matrix and LFO also contribute. Their tests use these implementations as independent comparison paths. Clang's three remaining optional integer conversions are the two random values and the Classic transient's bounded gain ramp. [Adapted firmware](../../Source/Engine/ShruthiPort/adapted/shruthi) · [HD implementations](../../Source/Engine/ShruthiPort/include_first/avrlib_hd)
- **Removed code.** The desktop build uses a host editor and board implementations. The removed hardware editor formatting, knob pickup and random-value methods, physical routing/LED outputs and their lookup tables had no desktop or test callers. The separate board multiply helpers still have production and test callers. The desktop parameter record and patch format keep the same fields. [Adapted parameters](../../Source/Engine/ShruthiPort/adapted/shruthi/parameter.h) · [Board arithmetic](../../Source/Engine/DspBoard/BoardArithmetic.h)

### Equivalence and qualification

The arpeggiator visits at most eight held keys and four octaves. Its random indices start as nibbles. Signed host cursors retain the negative sentinel and both rollover endpoints. The octave and note values stored during any update fit in the old signed bytes. The sequencer remembers the last transposition when all keys are released. Its MIDI offset from middle C ranges from −60 through +67. HD wavetable offsets use the same 129-byte row stride, and the PWM offset still wraps to 16 bits after shifting.

Two independent shipping-HD builds ran the same seeded MIDI inputs through the public firmware interface. The arpeggiator covered every direction, octave range and chord size, including release and replacement of a held key. The step sequencer exercised the same changing chords and transposed steps. Across 320 runs of 160 ticks, all 2,048,000 raw audio bytes and all 614,400 bytes of pitch, VCA, LFO, gate, note-count and RNG state matched. The combined SHA-256 was `8d47f48ef77ca0c90004d2a7094a5caeaf077592fd6e009f6277e1988419289c`.

GCC and Clang each verified all 65,536 signed words for 14-bit clipping and high-byte extraction, all 65,536 oscillator byte pairs for the half mixer, and all 16,777,216 byte/addend/limit triples for both add-and-clip orders. The six focused regression executables passed, including 1,020,480 voice checks, 840,000 LFO block pairs and 82,210 modulation-matrix checks. The local x86-64 GCC Release mixer retained its vectorized operations and 4,130-byte function size. Its instruction scheduling changed. Wider private cursors increased `sizeof(Part)` from 3,512 to 3,520 bytes on this ABI. These checks do not measure callback latency.

The native Windows and Linux profiles and the 125-case factory/effects differential remain final CLEAN gates. Dispatching Linux qualification against the CLEAN branch includes that differential and requires its success. [Linux qualification](../../.github/workflows/linux-qualification.yml)

## Reachability for future warning cleanup

Audit deletion candidates against the generated build graph as well as tracked sources. Include shipping targets, test-only reference libraries, imported source revisions and conditional variants. Inspect each compiler command's definitions, include order, forced includes and dependency trace. A CMake template or overlay can generate an active caller whose translation unit only exists in the build directory.

Use a test-enabled compilation database or target commands from Ninja, including `SwaraBoardReference` and the HD/Classic comparison objects. Check generated files named by the commands, and follow include adapters back to their defining headers. For an MSVC target, also check the evaluated `/FI` options and include trace. Before submitting a deletion in one of these dependency paths, build the affected reference target and run the CTest executable that uses it.

The generated board-effects source still uses the two signed-by-unsigned multiply helpers removed by PR #57. Its `avrlib/op.h` resolves first to the independent board reference adapter. That adapter owns the historical helper bodies so the reference keeps its existing arithmetic and remains independent of the production board math. [Reference build target](../../Tests/DspBoard/CMakeLists.txt) · [Reference adapter](../../Tests/DspBoard/Reference/avrlib/op.h)
