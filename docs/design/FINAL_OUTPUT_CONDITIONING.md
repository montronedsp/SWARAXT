# Output conditioning design review

The verified starting point is `68d28592ae46045504dc10b52a672658728ba6bc` (PR #50). The final output sees the selected Classic or Dual bank, shared board effects and reconstruction, output gains, then host SRC and 0.7 Hz protection. [Production signal flow](INSTRUMENT_OUTPUT_SIGNAL_FLOW.md)

## Architecture comparison

| Candidate | Evidence | Decision |
|---|---|---|
| A. Universal host pole | Fixed-input replay over 144 effects, Dual routing and panic streams shows that already-protected non-panic processing agrees closely with the universal pole. In Classic FX-Off the largest measured peak difference was `0.0016934` in the replay. State and wake changes require a live comparison. | Preserve the qualified dry bypass for this change. |
| B. History-aware final protection | The 0.7 Hz pole protects Dual, effects and residual path history. The legacy CC120 exception emitted nonzero raw SRC history in 32 of 34 captures. Discarding that history eliminates the exception. Measurements required a short de-click to avoid an abrupt cut. | Retain the history guard and remove the raw emergency bypass. |
| C. Native board coupling | The verified R13/C1/R3 stage has an exact DC zero. In the nominal high-impedance model the corner is 0.338397 Hz. Native replay reduces the measured low-frequency component substantially in some FX cases. It also changes transient phase and peak. Gains and transitions downstream still require protection. | Keep the model and independent evidence. Shipping integration and reference admission remain open. |

The matched native replays operate directly on the DAC reconstruction stream. At 48 kHz host rate, positive comb's native peak changed from `1.32833` with the reference 0.7 Hz pole to `1.35263` with C1 and the pole. The largest absolute late-window mean changed from `0.045828` to `0.022357` in the distortion fixture among these five reference traces. The delay-dub fixture reached a near-constant native DAC level of `−0.973377` late in the render. C1 reduced that late mean to `0.000337` before the simulated host pole. These are measurements of the native replay stream in normalized samples. They cannot establish plugin peak or integrated dormancy behavior. [Circuit derivation](DSP_BOARD_OUTPUT_CIRCUIT_MODEL.md)

The output-stage experiments keep the mixer, filter, VCA, firmware effects arithmetic and converter coefficients fixed. A separate Windows processor build also exercised the nominal C1 stage before native gains with the host pole retained. It kept rendering until the native FX output had settled to zero. That trial passed the closed-form circuit step checks and the CC120 processor suite.

## CC120 lifecycle

The previous panic branch reset the host pole and emitted the existing read support directly. Clearing the whole pending SRC window removes that path without moving the sample clock. A direct clear increased the measured event step from `0.0068` to `0.4340` in the long-release test. Using the previous accepted host sample as the start of a one-millisecond smoothstep reduced the step to `0.0114` in that case. The outgoing envelope adds a bounded signal independently of fresh note processing. The host pole is reset once at panic and remains available immediately for new samples.

Across 34 paired panic renders, all 34 pre-event streams matched byte-for-byte. The maximum first-millisecond step decreased from `0.94536` to `0.03302`. Exact silence in the last second of the three-second post-event window increased from 4 to 30 cases. The number of audible retriggers remained 32 in both sweeps. In a separate fixture, old filter output restarted the cleared positive comb, with post-panic peaks of `0.8002875` in Classic and `0.0569084` in Dual. Clearing the selected filter's sounding history brought both cases to exact zero without changing the firmware voice or losing the subsequent scheduled notes.

### Zero-input effects and dormancy

Long native-stage traces show exact filter closure during distortion and pitch test cases. The integer FX path still emitted constant levels of `0.1201171875` and `0.0078125` respectively at the tested settings. Classic stopped native rendering around two seconds and replaced those levels with zeros. The resulting step produced another host-pole transient, peaking at `0.116335` in the distortion render. Dual retained the constant stream behind the host pole and continued native rendering. Normal late-window measures of the pre-blocker stream are therefore insufficient to prove orderly settlement. This behavior is separate from leakage of pre-panic audio.

| 48 kHz case | Existing reconstruction and host pole, peak 2–3 s after CC120 | With nominal C1, same window | Native frames rendered during the 12 s release, existing → C1 |
|---|---:|---:|---:|
| Classic distortion | `0.1163349` | `0.0013388` | 78,480 → 300,720 |
| Dual distortion | `0.0000158` | `0.0013388` | 470,600 → 300,720 |
| Classic pitch | `0.0075665` | `0.0000871` | 78,480 → 250,320 |
| Dual pitch | `0.0000010` | `0.0000871` | 470,600 → 250,320 |

The physical trial eliminated the Classic step at the drainage handoff and reached exact final silence in all six twelve-second test cases. The slower C1 decay raised the two-to-three-second peak in Dual and increased native rendering time in Classic. Its effects on the approved FX sound and lifecycle still require separate admission. The draft contains the panic lifecycle correction with the existing DAC reconstruction and final protection.

The candidate removes the raw bypass branch and its per-sample blocker reset. The one-millisecond de-click stores the previous host value and uses a countdown while active. It adds no buffer and introduces no host delay. [Acceptance contract](../audits/OUTPUT_SAFETY_CONTRACT.md)
