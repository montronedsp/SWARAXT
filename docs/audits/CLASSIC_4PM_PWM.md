# Classic 4-Pole Mission resonance PWM

The production change is confined to `SwaraXtEngine::updateFilterFromShruthi()`. Classic sends the high byte of `rawResonance * 92` into the existing `/ 255.0f` conversion. This applies to Eco, Normal and High. Here, normal mode refers to the source firmware's 4-Pole Mission setting. Dual still receives the raw firmware byte. The Classic circuit, quality settings and gain stages use their existing equations.

## Reference and scope

The comparison is based on released v1.4.0, commit `c01f60cc6df322aafc4f3ecd2d7c2d73f84511ba`. The pinned Shruthi source is `56bfe78a27cd7430ab4531439d4efc2834353b17`. Its [`FillAudioBuffer` 4PM branch](https://github.com/pichenettes/shruthi-1/blob/56bfe78a27cd7430ab4531439d4efc2834353b17/shruthi/shruthi.cc#L180-L199) invokes the multiplication only with overdrive clear. The [pinned `avrlib` implementation](https://github.com/pichenettes/avril/blob/af7266e5b48ae20c0f83d4352c75c1068545cffc/op.h#L335-L345) copies the high product byte from AVR register `r1`. The maximum transmitted code is 91. Raw codes 0 through 2 map to zero.

`SwaraXTClassicResonancePwmTests` drives each of the 256 raw byte values through the normal processor callback with a deterministic resonance modulation row. It observes the actual firmware byte and compares Classic's target with an independently accumulated high product byte. The test rejected the released mapping at raw byte 1 and passed all 256 on this branch.

## Measurement method

- Both builds used MSVC 19.44.35222 and pinned JUCE 9.0.1. The processor fixture uses identical MIDI note, velocity, timing, controls and 48 kHz host blocks for each pair.
- `SwaraXTOutputConditioningCapture` can reproduce `factory 8 4`, `classic-resonance 9 4`, `effects 2 4` and `routes 2 4`. Each invocation also needs a fresh output directory. The factory pass keeps the shipped presets and compares serialized state. The Classic sweep removes routes to resonance so the raw zero comparison is unambiguous.
- Peak is measured against digital full scale. Sustain RMS and tapered DC estimates use the last three held-note seconds, or the entire held interval where shorter. A finite musical average alone cannot establish persistent DC.
- The circuit-only probe used the existing board core, the shipping 2×/4× oversampling factors and the 4/8-iteration budgets. A 0.5-second sine burst at a 2.7 V cutoff CV seeded the loop with the VCA held open. A sustained response required RMS above `1e-5` in the final 0.25 seconds and at least 98% of the preceding window's RMS. The probe tests the modeled circuit under those conditions. Rail occupancy counts frames where any modeled stage reaches 99% of its ±5 V buffer rails. THD uses coherent harmonics two through six divided by the fundamental.

## Matched renders

All 57 factory state blobs matched. Fourteen complete factory audio timelines matched byte-for-byte, and 43 changed with the new Classic resonance amount. The largest factory held-note peak moved from 0.89250 to 0.71505 FS. Neither set reached full scale. All three raw-zero resonance timelines matched exactly, one per quality setting.

| Preset | MIDI note / velocity | Peak before → after (FS) | Sustain RMS before → after (FS) |
|---|---:|---:|---:|
| Follow! | 60 / 110 | 0.79360 → 0.50387 | 0.32923 → 0.21739 |
| puddle | 96 / 127 | 0.83547 → 0.42601 | 0.44197 → 0.16725 |
| bitbass | 36 / 127 | 0.35928 → 0.37008 | 0.10341 → 0.11790 |

Follow!'s tapered sustain mean changed from −1.19e-4 to −1.98e-5 FS. Both bitbass and puddle remained within 1.3e-7 FS in the same measure. The larger pythagor finite-window mean is byte-identical across builds and varies between windows. Sequenced Motion also shows window-dependent variation. These captures leave persistent DC in those musical cases inconclusive.

## Circuit probe

For the modeled 2.7 V cutoff condition, the released mapping sustained oscillation from raw code 177 in all three qualities. The corrected mapping produced no sustained response across all 92 attainable PWM codes in that fixture. Its largest absolute late-window mean across those codes was `5.95e-8` FS.

| Quality | Rails at 0.4 FS drive, raw 255 | Small-tone coherent fundamental at raw 255 (FS) | THD at raw 255 |
|---|---:|---:|---:|
| High | 18.77% → 0% | 0.01866 → 0.00204 | 11.27% → 0.000021% |
| Normal | 18.72% → 0% | 0.01893 → 0.00204 | 12.56% → 0.000021% |
| Eco | 15.94% → 0% | 0.00674 → 0.00204 | 7.56% → 0.000021% |

The small-tone probe uses 0.003 FS input at about 688 Hz. The released raw-255 response can contain non-harmonic self-oscillation alongside the stimulus, so the coherent fundamental and THD describe those extracted components. The stage rail fractions are modeled values under the stronger drive condition.

## Dual and lifecycle checks

The Windows Dual headless references, both Section 2 control and integration suites, and the engine tests passed. All 42 paired Dual routing and tap cases and all 34 paired Dual effects cases were byte-identical across full timelines. The full effects sweep exercised every program at both control endpoints. It produced no new full-scale crossing or lost sounding retrigger. The released reference files are preserved.

The nine focused audition checks passed, including Classic and Dual dormancy, wake, filter quality ownership and manual bank switching. The local VST3 has a `4PM R01 Research` display name supplied at build time. Its product version and VST3 class IDs match the released bundle.

## Reference disposition

The Windows Release run passed 17 of 18 selected CTest targets. The Classic audio parity target reported exactly four expected mismatches. Low resonance, high resonance, normal envelope and noise only all supply nonzero Classic resonance. Its four remaining cases matched. All 22 integrated FX references, all 30 host SRC references, and all six Dual headless references matched. The unchanged cutoff, IR3109 board and production solver tests passed. No unexpected regression was observed in the exercised cases.

The draft is for operator audition. Audio references still describe v1.4.0, and the hosted qualification matrix awaits the audition decision.
