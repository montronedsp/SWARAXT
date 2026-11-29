# Factory preset DC qualification

Baseline source `68d28592ae46045504dc10b52a672658728ba6bc`. All 57 programs were enumerated from the processor and rendered as loaded at 48 kHz, with 256-frame callbacks and 120 BPM host transport. Every authentic program selected Classic FX-Off. Each timeline includes one second of idle, 60 seconds held, approximately 10 seconds after Note Off, a retrigger and its release. Idle output was exactly zero in all 57 cases. Experimental variants are counted separately below.

The table records the normalized sample units used by the plugin. The sustain column gives the signed average of the late 30 seconds, followed by the multiscale batch uncertainty. The verdict also accounts for harmonic fit and disagreement between the late windows. PASS applies to the measured sustain target and exact release silence for this render. INCONCLUSIVE calls for a longer or better-isolated observation. In particular, a stable periodic component can raise the finite-window estimate without a persistent offset.

The full state bytes, SHA-256 fingerprints, stage logs, harmonic estimates and 1, 2, 5, 10, 30 and 60 second convergence estimates are retained with the captures. Reproduce them with `SwaraXTOutputConditioningCapture <new directory> factory 60 10` and `python Tests/DcAudit/analyze_output.py <directory>`. See [measurement source](../../Tests/DcAudit/OutputConditioningCapture.cpp) and [analysis source](../../Tests/DcAudit/analyze_output.py). File names `preset-N.state` contain the authentic serialized factory state.

| ID | Factory program | SHA-256 prefix | Note / velocity | Attack peak | Late mean / batch uncertainty | Last release second peak | Last nonzero after release (s) | Verdict |
|---:|---|---|---:|---:|---:|---:|---:|---|
| 0 | Saw Bass | `cac513327c34` | 12 / 100 | 0.304 | -6.67e-05 / 0.000729 | 0 | 1.649 | INCONCLUSIVE |
| 1 | Pulse Lead | `7364ea31ec20` | 24 / 64 | 0.2382 | +9.2e-06 / 0.000376 | 0 | 1.099 | INCONCLUSIVE |
| 2 | Wavetable Tone | `26c3f3151c41` | 36 / 127 | 0.3307 | -1.06e-06 / 0.000703 | 0 | 1.250 | INCONCLUSIVE |
| 3 | CZ Metallic | `1b6385f55435` | 48 / 40 | 0.3005 | -3.17e-06 / 0.000146 | 0 | 1.397 | INCONCLUSIVE |
| 4 | FM Bell | `beb98686896b` | 60 / 110 | 0.3848 | +9.07e-06 / 0.000201 | 0 | 0.784 | INCONCLUSIVE |
| 5 | Vowel Formant | `4d23016266e4` | 72 / 1 | 0.3253 | -2.02e-06 / 4.31e-05 | 0 | 1.416 | PASS |
| 6 | 8-Bit Land | `9bc887c53953` | 84 / 90 | 0.3912 | -1.12e-06 / 7.45e-05 | 0 | 1.244 | PASS |
| 7 | Noise Perc | `71185b8903dc` | 96 / 127 | 0.3195 | +0 / 0 | 0 | 0.000 | PASS |
| 8 | Sequenced Motion | `7a9c303239e2` | 12 / 100 | 0.3416 | +5.51e-08 / 0.000465 | 0 | 1.889 | INCONCLUSIVE |
| 9 | Resonant Bass | `1f29e787a266` | 24 / 64 | 0.393 | +1.67e-05 / 0.00055 | 0 | 1.151 | INCONCLUSIVE |
| 10 | Self-Osc Filter | `4d926cc8d55a` | 36 / 127 | 0.6561 | +5.72e-05 / 0.000837 | 0 | 1.295 | INCONCLUSIVE |
| 11 | Flo bass | `6176307091bb` | 48 / 40 | 0.3494 | -4.39e-06 / 0.000168 | 0.000362 | 10.000 | INCONCLUSIVE |
| 12 | Follow! | `14335c6c2659` | 60 / 110 | 0.7798 | +1.32e-05 / 0.000643 | 0 | 4.185 | INCONCLUSIVE |
| 13 | ElectroB | `4b829f177b92` | 72 / 1 | 0.2999 | -3.29e-07 / 4.77e-06 | 0.000373 | 10.000 | INCONCLUSIVE |
| 14 | woblbass | `fbf18939ba8b` | 84 / 90 | 0.4436 | -1.11e-07 / 1.52e-05 | 0 | 0.993 | PASS |
| 15 | digobass | `605bccea4731` | 96 / 127 | 0.5124 | +9.59e-08 / 1.01e-05 | 0 | 0.742 | PASS |
| 16 | pythagor | `ae7b6d448b75` | 12 / 100 | 0.6352 | -0.00019 / 0.0027 | 0 | 5.227 | INCONCLUSIVE |
| 17 | noleleva | `0ce50de6e34a` | 24 / 64 | 0.05927 | -2.02e-06 / 0.000485 | 0 | 1.505 | INCONCLUSIVE |
| 18 | ahhparis | `709e30aa82a3` | 36 / 127 | 0.07597 | +4.78e-06 / 0.000187 | 0 | 1.378 | INCONCLUSIVE |
| 19 | repliknt | `1b67f1ea956b` | 48 / 40 | 0.02836 | +5.82e-06 / 0.000411 | 0 | 5.150 | INCONCLUSIVE |
| 20 | pwmstrng | `121666ce3332` | 60 / 110 | 0.1648 | +4.65e-05 / 0.000712 | 0 | 3.300 | INCONCLUSIVE |
| 21 | dahkand | `6c8c7fe3f3f1` | 72 / 1 | 0.3661 | -1.43e-06 / 1.61e-05 | 0 | 0.647 | PASS |
| 22 | deetoon | `b7d2aed43cf7` | 84 / 90 | 0.6242 | +1.6e-05 / 0.000853 | 0 | 1.303 | INCONCLUSIVE |
| 23 | cowgirl | `2241653dd448` | 96 / 127 | 0.546 | +1.25e-06 / 0.000371 | 0 | 1.801 | INCONCLUSIVE |
| 24 | voxelito | `5e29fbeca0e5` | 12 / 100 | 0.1792 | +3.77e-05 / 0.00294 | 0 | 1.978 | INCONCLUSIVE |
| 25 | woodtock | `3819366fc7f1` | 24 / 64 | 0.1958 | -1.21e-05 / 0.000569 | 0 | 1.619 | INCONCLUSIVE |
| 26 | bitbass | `3b8c631cd8f0` | 36 / 127 | 0.3593 | +1.67e-05 / 0.000568 | 0 | 1.411 | INCONCLUSIVE |
| 27 | shorty | `8851215fa4e9` | 48 / 40 | 0.4461 | -2.33e-07 / 1.06e-05 | 0 | 0.938 | PASS |
| 28 | VICdbass | `05a245e75396` | 60 / 110 | 0.4405 | +9.07e-07 / 0.000353 | 0 | 1.593 | INCONCLUSIVE |
| 29 | sawwy | `7286721658eb` | 72 / 1 | 0.5186 | -8.99e-07 / 1.33e-05 | 0 | 1.019 | PASS |
| 30 | reason | `3cf7dd06c7a5` | 84 / 90 | 0.7762 | +2.96e-06 / 0.000134 | 0 | 1.622 | INCONCLUSIVE |
| 31 | puddle | `748ffc5cebe1` | 96 / 127 | 0.8221 | -4.27e-07 / 3.61e-05 | 0 | 1.341 | PASS |
| 32 | blopbass | `4a67e7ce9df2` | 12 / 100 | 0.5337 | +0.000139 / 0.00233 | 0 | 1.768 | INCONCLUSIVE |
| 33 | borg | `d4f2a11fad7d` | 24 / 64 | 0.5912 | +2.44e-05 / 0.00157 | 0 | 1.770 | INCONCLUSIVE |
| 34 | fatbass | `54fbf15e9a7b` | 36 / 127 | 0.2901 | -1.64e-06 / 0.00104 | 0 | 1.617 | INCONCLUSIVE |
| 35 | wowwy | `e159cf9265bd` | 48 / 40 | 0.3659 | -1.62e-06 / 0.000199 | 0 | 0.974 | INCONCLUSIVE |
| 36 | pulsar | `e6181bcae89c` | 60 / 110 | 0.8925 | -4.61e-06 / 0.000262 | 0 | 1.760 | INCONCLUSIVE |
| 37 | stringe | `78406668f291` | 72 / 1 | 0.3231 | +2.91e-06 / 5.32e-05 | 0 | 1.074 | PASS |
| 38 | bigStrng | `fb58623f99f5` | 84 / 90 | 0.1963 | +4.96e-07 / 3.48e-05 | 0 | 1.022 | PASS |
| 39 | simplBra | `07c5e13b4e3f` | 96 / 127 | 0.2429 | -6.18e-07 / 1.71e-05 | 0 | 1.324 | PASS |
| 40 | pwmBrass | `ecab0475203f` | 12 / 100 | 0.4355 | -6.7e-06 / 0.00126 | 0 | 1.836 | INCONCLUSIVE |
| 41 | arpSynth | `a184dc87def3` | 24 / 64 | 0.4135 | -4.5e-07 / 2.38e-05 | 0 | 0.717 | PASS |
| 42 | wasp | `da60b2e630de` | 36 / 127 | 0.4008 | -9.81e-06 / 0.000425 | 0 | 1.274 | INCONCLUSIVE |
| 43 | rendezVo | `3889980b8bfc` | 48 / 40 | 0.4758 | +1.01e-06 / 5.7e-05 | 0 | 1.478 | PASS |
| 44 | fullbell | `ec79584c77e1` | 60 / 110 | 0.371 | +2.26e-06 / 6.63e-05 | 0 | 0.991 | PASS |
| 45 | loFiFlut | `d7092b23b8dd` | 72 / 1 | 0.3164 | +4.9e-06 / 0.000106 | 0 | 1.321 | INCONCLUSIVE |
| 46 | NESsie | `763e20c531c4` | 84 / 90 | 0.4612 | -2.97e-05 / 0.000277 | 0 | 1.678 | INCONCLUSIVE |
| 47 | noisBell | `6fdc9a65b9e6` | 96 / 127 | 0.3343 | +0 / 0 | 0 | 0.000 | PASS |
| 48 | woice | `f235f7ce582a` | 12 / 100 | 0.162 | +5.47e-07 / 0.00039 | 0 | 1.655 | INCONCLUSIVE |
| 49 | wavesurf | `9dfd76c7034d` | 24 / 64 | 0.0696 | -5.24e-06 / 0.000585 | 0 | 1.591 | INCONCLUSIVE |
| 50 | lazrBird | `b427382c3930` | 36 / 127 | 0.5441 | +0 / 0 | 0 | 0.000 | PASS |
| 51 | 1996 Sub Bass | `b683d18da054` | 48 / 40 | 0.651 | -9.2e-07 / 0.000104 | 0 | 1.814 | INCONCLUSIVE |
| 52 | Ibiza Bass | `fed6d93b78b4` | 60 / 110 | 0.4426 | -3.81e-06 / 0.000419 | 0 | 1.416 | INCONCLUSIVE |
| 53 | Pong Fun | `4ae19986b338` | 72 / 1 | 0.224 | +3.1e-08 / 1.98e-06 | 0.000593 | 10.000 | INCONCLUSIVE |
| 54 | Sport Sub | `f37ee0f4e41f` | 84 / 90 | 0.7328 | -1.98e-07 / 8.69e-06 | 0 | 1.814 | PASS |
| 55 | Unwanted Truths | `dcf91d98128f` | 96 / 127 | 0.417 | +5.99e-09 / 6.59e-07 | 0 | 0.503 | PASS |
| 56 | Vowel drone | `6489bb6997a5` | 12 / 100 | 0.5896 | +1.31e-07 / 1.02e-05 | 0 | 1.059 | PASS |

The authentic pass produced 20 passes and 37 inconclusive sustain or release outcomes. Fifty-four programs reached exact zero in the final release second. Flo bass, ElectroB and Pong Fun retained low-level output after this window. Their peak residual was below 0.000594 in the observed interval. Further classification requires longer traces and state attribution.

## Controlled and adversarial captures

| Sweep | Observations |
|---|---|
| Factory overrides | 228 rendered configurations, four per factory preset. Classic and Dual Section 1 each ran FX Off and distortion at a matched note and velocity. 36 sustain windows passed and 192 were inconclusive at ten seconds. |
| Effects controls | 68 render cases including FX Off, all 16 programs, both banks and two parameter endpoints. The ten-second delay-dub and crush-delay-dub Dual windows exceeded the initial mean criterion while baseline input was still drifting. The longer cases were inconclusive for a stationary offset. |
| Dual tap/routing combinations | 42 cases across Section 1, Serial and Parallel, with LP/BP/HP combinations and FX Off or distortion. The ten-second sustain windows remained inconclusive. |
| Long adversarial renders | 20 windows of 60 seconds across 44.1, 48, 96 and 192 kHz for distortion, crush, positive comb, delay dub and crush delay dub. Five native signal-stage captures at 48 kHz support the separate circuit comparison. |
| Panic | 34 matched cases covering all effects and both banks. The pre-event streams were identical. The baseline exposed unprotected raw SRC history in 32 cases. The lifecycle candidate exposed none and reached exact silence in 30 of 34 final release windows. Stage captures attribute the remaining distortion and pitch output to constant integer FX output after filter closure. |

Reproduce the broader sweeps by substituting `variants 10 6`, `effects 10 6`, `routes 10 6`, `worst 60 16`, `panic 2 3` or `panic-stages 2 12` for `factory 60 10`. The file format stores one little-endian row per host sample with pre-protection, emitted output, flags and effect. The `.native` traces also store the host cursor at each native frame, allowing stage comparison without treating differently delayed signals as sample-aligned.

These measurements establish the baseline corpus. The model and intermediate processor trials have separate provenance. No reference or golden audio changes are derived from this corpus. [Design review](../design/FINAL_OUTPUT_CONDITIONING.md)

## Extended factory review

The 120-second sustain renders initially left 33 dry-DC results inconclusive.
The follow-up used overlapping Hann-squared windows from 10 to 60 seconds and
checked slow components with a full-rate spectrum. Fourteen more captures met
the observed `1e-4` FS dry criterion. Nineteen remain inconclusive because
resolved low-frequency variation limits separation of a stationary offset from
the musical signal. The largest absolute 60-second tapered estimate among
these 19 was `4.0e-6` FS. These are measurements of the specified notes and
velocities, with no claim for all notes or settings.

Separate extended release captures reached exact idle for Flo bass, ElectroB
and Pong Fun. These releases retain their factory duration. Sustain samples,
release settings and serialized factory content are evaluated independently.
