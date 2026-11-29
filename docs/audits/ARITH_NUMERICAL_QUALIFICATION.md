# ARITH numerical qualification

## Source and authority

The maintainer merged DC-FINAL-R as `5ea04adbca92503e76df60cbc17000aa80af91e3`. Its tree `77dbb03debb8bd25973135c49783fe94439c684d` matches tested head `5f9ead2437f5855e4bf4705c458a50b08a379f22`. The ARITH branch starts at the merge. Platform run headers, artifacts and the draft PR identify the exact candidate SHA for qualification. [DC-FINAL-R](https://github.com/montronedsp/SWARAXT/pull/51) · [Baseline Windows](https://github.com/montronedsp/SWARAXT/actions/runs/46247637568) · [Baseline Linux](https://github.com/montronedsp/SWARAXT/actions/runs/46247641141)

## Focused local evidence

| Check | Observed on SteamOS x86-64 |
|---|---|
| Independent residue oracle | 5,648,696 primitive comparisons passed separately under GCC, Clang and Clang UBSan. The narrower byte and groove proof also passed all 65,536 inputs per operation in all three configurations. |
| Release CTest | 10/10 passed across HD arithmetic, oscillators, vowel phase, modulation matrix, envelopes/LFO, voice, groove clock, Board algorithms and delay retirement/wake. |
| Host ring | 262,144 cursor pairs passed against both implementations through public capacity, block admission, byte read and write methods. |
| Portable preflight and comparator | 192 Python tests discovered. 162 passed and 30 Windows-only controls skipped on Linux. Six comparator tests include positive and negative fixtures and preservation of a first mismatch. |
| Reference admission | Linux and Windows immutable packages each admitted all 66 native cases. Each includes 8 audio, 22 integrated FX, 6 Dual SVF and 30 host SRC cases. Runtime comparison belongs to the appropriate platform workflow. |
| Production diagnostics | The full matched optional inventory fell from 542 to 419 GCC and from 416 to 318 Clang observations across the mission. |

The Linux reference package digest is `831dc460748a9ac35e2b6d709c476c79ae1d748b594da2c2c7b64071a560a731`. The Windows digest is `2b82a6f6abb197636dec3c748ae378bf5a2f6781f2cfcb0f51e76b1fe19e71f1`. The previous lifecycle proof on the identical baseline tree exercised 20,736 continuous-versus-dormant comparisons across nine delay modes. The candidate retains the Board feedback floor, delay storage and historical saturation. [Arithmetic design](../design/AVR_ARITHMETIC_SEMANTICS.md) · [Warning evidence](ARITH_COMPILER_DIAGNOSTICS.md)

## Final production and state checks

| Exercise | Result for R2 and R3 |
| --- | --- |
| Actual ring mixer | All 65,536 signed operand pairs at every one of 256 balance settings. Every one of the 16,777,216 output bytes matched independent floor and mixing equations. SHA-256 `4784a48ba5df8eb96575ead5ebdbb11e2f07b3ecb98c784a006ea8a175fb7b3a` matched under GCC, Clang and Clang UBSan. |
| Glide and oscillator pitch | All 65,536 signed differences at the 127 active ROM increments passed. All 16,384 modulation codes were checked on three destination lanes at six notes, for 294,912 actual oscillator increment checks per build. |
| LFO clock tracking | All 131,071 signed phase-error sums at six previous increments produced exactly the independent floored and clamped result in 786,426 actual PLL updates per revision. |
| Actual vowel reset | All 65,536 raw RNG/noise byte pairs at three increments and four phase threshold residues, for 786,432 checks of actual formant reset and phase per build. GCC, Clang and Clang UBSan passed. |
| Firmware state | 16,777,216 packed patch input combinations covering both operators, 5,898,240 parameter increments, and 11,520 seven-bit scales matched independent expectations. All 4,096 raga/note combinations gave a sounding pitch range of 0…16,258 after muted entries were removed. |
| Hot-path code generation | In isolated x86-64 `-O2` kernels, the original and final ring, glide high word and vowel product have the same instruction counts under GCC (8/6/3) and Clang (8/4/4), including return. Neither emitted a call, conditional branch or division. These are code-generation observations. End-to-end callback timing was not measured locally. |
| Focused retest | Ten candidate Release CTests passed. Portable preflight passed 162 tests with 30 platform skips. Both platform reference manifests retained their recorded digests and admitted all 66 cases. |

The first hosted comparison accepted all 57 factory timelines and their state. It rejected the effects fixture's upper endpoint. The unchanged parameter layout accepts CV1 up to 127 and CV2 up to 63. The final comparator checks those effective endpoints for both banks and rejects a CV2 value of 127. The four bypass controls, 64 enabled effects cases, render duration and byte comparisons remain required.

## Hosted evidence and review

The existing Windows and Linux workflows qualify the selected source SHA. An explicit Linux qualification dispatch on feature/portable-arithmetic also runs the extended paired GCC Release capture. Both builds use the same runner, toolchain, dependencies, capture source and terminal regression sources. They render 57 factory states and their complete sustain, release and retrigger timelines, plus 68 effects cases comprising 64 enabled effects and four bypass controls. Each render uses the engine seed 0x21, 48 kHz, 256-frame callbacks, a four-second sustain and a six-second release before retrigger. Both sides also run the Board fixed-point, pending-echo, retirement and wake regressions. The artifact retains source and toolchain identities, compact paired comparison results and detailed reproductions for discrepancies. The draft PR records run URLs and conclusions for the final SHA. [Extended workflow](../../.github/workflows/arith-differential.yml) · [Streaming comparator](../../scripts/ci/arith_differential.py)

Review requires successful native platform gates and a successful extended parity report for that SHA. No reference regeneration, macOS run or real-DAW acceptance is part of this candidate.

## Deferred findings

Phase::Step remains in the CLEAN backlog. Production rate admission bounds the FIR and cubic converter advance limits. The unused legacy 16-bit multiply-high definitions retain their prior disposition. The historical AVR clipping discrepancy lies outside the investigated shipping vowel and Q12 board ranges. Each remains deferred unless new evidence shows production reachability.
