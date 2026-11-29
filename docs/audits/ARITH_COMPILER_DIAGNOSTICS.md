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
