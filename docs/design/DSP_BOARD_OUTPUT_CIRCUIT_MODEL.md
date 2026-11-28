# DSP board output coupling

R13 (68 Ω) and C1 (4.7 µF) sit in series between the reconstruction amplifier and the loaded output node. R3 (100 kΩ) provides the discharge path. The optional R2 volume pot and the input impedance of the next device also load this node. The connectivity and component references are recorded in [DSP board output forensics](DSP_BOARD_OUTPUT_FORENSICS.md).

## Transfer function

Treating the reconstruction amplifier as an ideal voltage source, the signal sees the series arm `R13 + 1/(s C1)` and the shunt `R`. Here `R` is the parallel combination of the bleed resistor, the output load and, at full volume, the optional pot. The node transfer is non-inverting.

\[
H(s) = g\,\frac{s\tau}{1+s\tau},\qquad
g = \frac{R}{R+R_{13}},\qquad \tau=C_1(R+R_{13}).
\]

The high-impedance bypass model uses `R = 100 kΩ`, giving `g = 0.99932046` and `τ = 0.4703196 s`. Its corner is 0.338397 Hz. The optional 10 kΩ pot at full volume changes the corner to 3.697248 Hz before any external loading. A general pot setting requires modeling the loaded wiper divider. These are nominal component models and omit op-amp source impedance, capacitor leakage, tolerances and external cabling.

## Sampled model

Use the exact capacitor update under a held input. With `T = 1/fs`, define `p = exp(-T/τ)` and `a = -expm1(-T/τ)`. The pre-update state `q[n]` is the exponentially weighted low-frequency input potential.

```text
d[n] = x[n] - q[n]
y[n] = g * d[n]
q[n+1] = q[n] + a * d[n]
```

The immediate sample is `g` times the input step. Subsequent step samples are `A g pⁿ`; a step of either sign therefore excites the circuit even when final DC rejection is exact. The sampled transfer is `g(1 − z⁻¹)/(1 − p z⁻¹)`. It has no buffering latency and its passband magnitude and phase approach the continuous model as `T/τ` and signal frequency relative to the sample rate decrease.

Since `0 < p < 1`, the state update is a convex combination in exact arithmetic. Bounded input `|x| ≤ M` with `|q[0]| ≤ M` implies `|q| ≤ M` and `|y| ≤ 2gM`. For constant input the output converges to zero. The signed sum of `N` outputs telescopes to `g(q[N] − q[0])/a`. Step energy over all samples is `(Ag)² / (fs(1 − p²))` in normalized output units squared times seconds. This bound applies to the coupling stage and does not establish a maximum for the complete plugin or the connected amplifier.

## Validation and placement

The offline [coupling experiment](../../Tests/DcAudit/compare_coupling.py) uses a weighted prefix sum and compares it to the closed-form step and frequency responses. It injects both signs and five offset magnitudes into silence, bass, noise and time-varying gain, using the native rate and a representative host rate. The model also checks DC and the corner at rates from 8 kHz to 384 kHz. The implementation works in normalized digital units throughout.

The physical coupling follows DAC reconstruction in an active effects program. Placing it before the digital effects would allow the integer path to regenerate a DC component downstream. Placing a protective stage only there would leave final gain, mode switches and SRC history outside its coverage. A circuit model and a host output protection policy have different input domains and must be evaluated separately.
