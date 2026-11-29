# ARITH compiler diagnostics

## Matched production results

The baseline is main commit `5ea04adbca92503e76df60cbc17000aa80af91e3`, tree `77dbb03debb8bd25973135c49783fe94439c684d`. The original optional C++17 Linux Release inventory contained 542 GCC and 416 Clang observations across all scanned source categories. First-party production accounted for 78 GCC and 85 Clang observations. Two production translation units contained every observation targeted in this change. Both were replayed with the same compiler, definitions, include paths, optimization and supported warning switches before and after the patch.

| Compiler | Targeted before | Targeted after | All first-party observations in the two units, before | After |
|---|---:|---:|---:|---:|
| GCC 15.1.1 | 34 | 0 | 68 | 34 |
| Clang 20.1.8 | 33 | 0 | 70 | 37 |

The 33 source locations for the debug-tap and idle-test switches account for 66 observations. Their numeric guards now handle an absent definition explicitly. A switch defined as zero still disables the guarded operation. Existing presence-sensitive checks retain their distinct meaning. GCC also diagnosed the mixed signed/unsigned subtraction in the host ring. Its free capacity is now the 511 usable positions minus the readable count. A public-API test enumerated all 262,144 read/write cursor pairs with empty, full and wraparound cases. [Host ring](../../Source/Engine/ShruthiPort/host/audio_out.cc) · [Engine feature guards](../../Source/Engine/SwaraXtEngine.cpp)

## Compiler policy

MSVC retains /W4, /permissive- and /WX on targets enrolled in warnings-as-errors. GCC and Clang retain -Wall, -Wextra and -Wpedantic. Enrolled C++ targets also treat a missing value return as an error. Existing warning-clean standalone targets keep full -Werror. Mixed first-party and imported firmware targets share upstream translation units and headers. The optional conversion, promotion, exact-comparison and undefined-macro diagnostics remain review inputs. [Target policy](../../cmake/CompilerWarnings.cmake)

The earlier inventory grouped 487 external observations across JUCE and the imported firmware. The candidate leaves those dependencies at their admitted revisions. Intentional exact comparisons in converter retirement and parameter/cache updates retain their behavior. The broad optional inventory was not rerun for this change. The table reports the measured reduction in the two matched translation units and makes no extrapolation to every platform or build configuration.
