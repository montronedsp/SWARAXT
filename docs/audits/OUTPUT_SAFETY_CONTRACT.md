# Output safety contract

## Scope and units

All levels are normalized emitted plugin samples. A magnitude of one is digital full scale. The FX path can exceed that level. The downstream host, interface and amplifier determine the physical level.

| Property | Acceptance criterion |
|---|---|
| Persistent offset, protected paths | Magnitude below `1e-5` (−100 dBFS), supported by convergent observations or a constant-input proof |
| Qualified Classic FX-Off bypass | Magnitude below `1e-4` (−80 dBFS) under the same evidence standard |
| Nonfinite emitted samples | Zero in the supported parameter and sample-rate domain |
| Unqualified history bypass | Zero nonzero samples routed around the required protection |
| Settled idle | Exact zero after the eligible voice, FX, SRC and DC states have settled |
| Audio callback | Zero allocations or waits introduced by conditioning |
| Additional buffering latency | Zero samples. The total remains 384 native samples, or 9.792 ms |

Report finite observation windows and unsettled means separately. A nonzero window average can measure oscillation, a change in duty cycle or circuit settlement. A finite step still has an initial transient even if a filter has an exact zero at DC. Record step peak, decay, signed mean and energy separately from the sustained-offset criterion.

## Host pole

For a finite supported sample rate `fs`, the exact-arithmetic recurrence is `y[n] = x[n] − x[n−1] + p*y[n−1]` with `p = exp(−2π·0.7/fs)`. The float coefficient remains strictly between zero and one from 8 to 384 kHz. The impulse sequence is `1, −(1−p), −(1−p)p, …`. Its absolute sum is two, so bounded input of magnitude `M` and zero initial state imply a bound of `2M` before roundoff. The signed sum telescopes through the state. A constant step `A` produces `A pⁿ`, with zero limiting output. A discontinuous reversal is a second step and can be nearly twice the magnitude of the original offset.

For each prepared SRC kernel, the maximum absolute row sum gives a bound `L` for conversion of a stream of magnitude `N`. Linear interpolation between rows preserves the row-norm bound. Hence `LN` bounds the SRC stream and `2LN` bounds the zero-state host pole in exact arithmetic. With a held, already-emitted sample of magnitude `P`, the panic de-click contribution is bounded by `P` for one millisecond. The shape is `r²(3−2r)` for `r` decreasing from one to zero and starts at the previous host sample. Its per-sample gain change is bounded by `1.5 / length`. This is a component-wise bound. Quantitative end-to-end bounds across every parameter combination remain open.

## Lifecycle

- While Dual runs, an effect is active, or the effect path can still sound, protect the host stream. After contamination ends, retain protection through queue drainage and the existing Classic coupling guard. Classic FX-Off bypass depends on that history.
- On CC120, discard sounding history while holding SRC cursors and fractional phase. Retain the 0.7 Hz policy for samples rendered after the event. De-click with one bounded decay of the last emitted sample. A repeated panic during that decay leaves its end time fixed. CC123 follows normal envelope release.
- Dormant entry requires a voice and effects silence proof. Exact-zero effect output uses existing SRC and DC drainage. A nonzero effect output requires a zero-input fixed point and an exactly uniform SRC window. The host pole continues from its existing state until the residual reaches `1e-7`. A looper may legitimately keep producing audio until stopped.
- A gain or routing change can introduce new low-frequency energy downstream of a physically coupled stage. That makes routing and ownership proof part of the final protection contract.

## Evidence and remaining checks

The fast board safety suite verifies both polarities and ten step levels against the 0.7 Hz time constant and the settled threshold at six sample rates. The CC120 processor suite verifies actual output and MIDI lifecycle at multiple rates and offsets. The terminal-output regression measures the delayed Classic and Dual distortion and pitch timelines at 8, 48 and 384 kHz. It checks exact dormancy and retrigger on both sides of retirement. The extended offline capture includes factory, effects, routing and panic timelines. Final native qualification, allocation and timing baselines, and full platform validation are separate gates. [Capture and analysis](FACTORY_PRESET_DC_QUALIFICATION.md)
