<!--
SPDX-FileCopyrightText: 2026 MontroneDSP
SPDX-License-Identifier: GPL-3.0-or-later
-->

# HD synthesis research

The comparison baseline is official v1.4.0 at
`c01f60cc6df322aafc4f3ecd2d7c2d73f84511ba`. Remote main had the same commit
when the research branch was created. The build uses the pinned Shruthi
tree at `56bfe78a27cd7430ab4531439d4efc2834353b17` and JUCE 9.0.1.

## Render paths

The shipping `HdVoice` class is a faithful firmware port. Its Original
oscillators use byte ROM, fixed-point phase, table interpolation and
waveform-specific integer arithmetic. Returned samples can travel briefly
as floats, but `ByteFromSample` recovers the oscillator bytes. The mixer
applies byte gain truncation, combines sub, transient and noise sources in
byte arithmetic and writes bytes to the host ring. The ring converts a
sample to `(sample - 128) / 128` at the native filter input. These
operations retain their existing behavior.

The renderer is fixed for the lifetime of the processor and selected
before preparation. Each path uses the same firmware transaction at
20 MHz / 510 with 40 samples per transaction. Both paths use the same
envelopes, matrix, note ownership, oscillator increment interpolation,
tuning, CV destinations and delay. The HD renderer reads the two admitted
phase increments and shape controls after the firmware destination update.
It owns two audio phases. The ring uses the same fixed capacity and
cursor rules with separate byte and float storage. Only the selected
storage is written. The existing post-mixer gain, filter selection,
analog path, effects, native-to-host SRC and output conditioning follow
that boundary.

HD silence, saw, pulse and triangle use bipolar floating-point samples.
A finite Fourier series contains at most 64 harmonics and tapers partials
between 90% and 100% of Nyquist. A fundamental at or above Nyquist is
muted. The 64-harmonic ceiling rounds the bottom register slightly. A held
wave and pitch contain no intentional out-of-band partials. Changes in pitch,
shape, duty or clipping at native block boundaries produce sidebands.
Diagnostic sine has no patch shape ID.

The older unused analytic renderers remain separate. Their continuous
triangle and analytic sub shapes do not provide the same band-limiting
contract. The transient implementation also has its own one-shot behavior.

Saw lifts the ramp segment below the firmware threshold by the same
half-parameter step in normalized units. Triangle clips the trough to
the threshold, including its resulting cycle mean. These are continuous-
amplitude interpretations of the control behaviors. Pulse uses the
phase difference `0.5 - parameter / 256` for its short interval and the
nominal PWM gain for nonzero parameter. The Original note-zone
attenuation and 2-sample hold are specific to its ROM PWM renderer.

SUM uses `osc1 * (1 - balance) + osc2 * balance`, with the firmware
balance destination scaled from 0 to 255. Zero inputs give exact zero.
The board uses the existing 5 × 128 / 255 V per normalized Classic input
unit and the existing post-mixer trim. This is the model's nominal voltage
scale. The two paths therefore share a gain convention at the analog
boundary. Their peaks, RMS levels and driven filter response can differ
with waveform harmonics and Original mixer rounding. The HD mixer uses
linear weights throughout.

AUDIO remains a one-transaction-delayed byte-domain modulation source.
The admitted firmware transaction from main
`5114540eef538453aea10a7162d5543c894a9835` advances the
primary oscillators before testing the final VCA byte. While the byte is
zero, Original publishes 128 and HD publishes exact float zero. Neither
renderer advances the mixer-owned RNG, sub or transient state in this
case. The following control block sees the first pre-mix oscillator
sample as AUDIO. While the VCA is open it sees the preceding mixed
sample. HD rounds and saturates only this control copy.

During engine dormancy the audio phases and last AUDIO sample hold until
native rendering resumes. Note On does not reset the HD phases. A hard
engine reset clears them and resets the AUDIO control copy to its neutral
code.

## Capability matrix

| Category | Values | HD research behavior |
|---|---|---|
| Oscillator shapes 0–3 | None, Saw, Square/PWM, Triangle | Supported. Shape parameters remain active for Saw, PWM and Triangle. |
| Oscillator shapes 4–10 | CZ Saw, CZ Resonance, CZ Triangle, CZ Pulse, CZ Sync, Quad Saw Pad, FM | HD shape renderers. CZ and FM use a local 32× evaluator and decimator. Quad saw uses four independently phased PolyBLEP ramps. |
| Oscillator shapes 11–19 | Wavetables 1–8 and user wavetable | Float interpolation of the waveform and table sweep, with pitch-dependent harmonic pruning. |
| Oscillator shapes 20–24 | 8-bit Land, Crushed Sine, Dirty PWM, Filtered Noise, Vowel | Explicit phase-bit and hold behavior, separate HD noise state, and oversampled ROM formants. |
| Oscillator shapes 25–34 | Wavetables 9–18 | Same playback as the first eight banks. |
| Diagnostic waveform | Analytic sine | Test interface only. |
| Mixer operators 0–2 | SUM, Sync, Ring Mod | Float. Sync resets the slave at the master's wrap within the native sample. Ring Mod blends oscillator 1 with the half-scaled product. |
| Mixer operators 3–8 | XOR, Fuzz, Crush 4, Crush 8, Fold, Bits | XOR and Bits encode samples for their bitwise operations. Fuzz interpolates the existing ROM curve. Crush holds samples and Fold rotates to the opposite half-cycle of the amplitude domain. |
| Mixer operators 9–13 | DUO, Ping Pong 2, Ping Pong 4, Ping Pong 8, Ping Pong Sequence | Firmware bass-note ownership and source-mask logic. |
| Sub types 0–5 | Square, Triangle and Pulse at each of the two sub octaves | Band-limited float waveforms at the firmware-derived increments. |
| Transient types 6–10 | Click, Glitch, Blow, Metallic, Pop | Float gain and the firmware envelopes. Glitch and Blow use dedicated HD noise. |
| Noise source | Mixer noise level or noise modulation | Independent uniform bipolar float signal drawn from a 24-bit sample value. |
| Effects | FX Off and existing post-filter effects | FX Off is the primary audition path. Active effects retain the 12-bit firmware processing boundary. |

Fresh HD instances start on the existing Pulse Lead factory patch.
Factory comparison found a separate compatibility case with **Self-Osc
Filter**. Its preset settings select a muted primary mix with zero sub
and zero noise. The Original integer mixer supplies a nonzero residual.
The exact float zero in HD leaves the unchanged Classic circuit at its
zero-input equilibrium. Setting the existing Noise control to 2, the
first effective step, restores the tone in the two measured HD cases.
No preset values were changed for this comparison.

## Local build and measurement

Configure the existing Windows x64 Release preset with
`-DSWARA_HD_RESEARCH_PLUGIN=ON` and build `SwaraXT_VST3`. The output is
**Swara XT HD Research**, plugin code `SwHr`. It has its own VST3 class,
bundle and user-data directory. A normal build retains the Original
renderer, product name and class. Both modes are available to the
headless tests without adding any host parameter or saved-state field.

The headless `SwaraXTHdSynthesisTests` checks coherent oscillator
harmonics at three pitches against independent analytic coefficients,
Nyquist handling, narrow PWM, triangle shaping, phase continuity, ring
wrap/reset, sub-byte resolution at the analog input, exact silence,
all shaped sources and mixer operations, and panic/retrigger with Classic and Dual across
all three quality settings. An optional output directory captures
matched Original/HD host samples, native inputs and timing. Run
`Tests/Synthesis/analyze_captures.py <capture-directory> <output-directory> --plots`
to generate the 24-bit audition WAVs, measurements and spectra.
The offline exporter uses NumPy and optionally Matplotlib.

The coherent unit fixture checks the static oscillator waveforms before
filtering. Instrument captures use a Blackman–Harris window over the same
settled portion of each note. Non-harmonic energy includes alias products
as well as other spurs outside the measured harmonic lobes. CPU figures
include the actual analog path, SRC and capture overhead. They describe
the measured session rather than a callback deadline guarantee.

## Recorded circuit-input comparison

Windows x64 Release used the same VS 2022 compiler, JUCE and model
settings for both renderers, 48 kHz host rate and irregular blocks of
127, 32, 192 and 65 samples. Controlled notes use MIDI 36, 69 and 108.
The primary runs use Classic High with FX Off and unity post-mixer trim.

| Measurement | Original | HD |
|---|---:|---:|
| Low-level A4, nonzero samples below one byte step | 0 | 14,791 |
| Low-level A4, mean at analog input | −0.02362 | −0.000000072 |
| Low-level A4, RMS distance to nearest byte code | 0 | 0.00230 |
| Saw MIDI 108, native non-harmonic/AC energy | −42.87 dB | −88.27 dB |
| Saw MIDI 108, filtered non-harmonic/AC energy | −21.43 dB | −87.21 dB |
| Saw MIDI 108, estimated pitch error | −0.0064 cents | −0.0064 cents |
| Subtractive example, host RMS | 0.38558 | 0.38544 |
| FX program 5 example, host RMS | 0.39786 | 0.39741 |

Levels use normalized signal units. The low-level step is 1/128. In
the HD example those smaller samples remain present at the function
argument of the selected analog process. The distance from the byte
grid measures information excluded by an 8-bit transport. It is not a
loudness measurement. The coherent diagnostic sine residual was
−153.45 dBc for the isolated oscillator. The analog filter and FX are
outside that sine measurement.

In the captured session, active callback median was 199/204 µs for
Original/HD on MIDI 36 saw and 764/804 µs in the subtractive example.
Mean native voice time for the subtractive example was 2.15/16.52 µs
per 40-sample transaction. The corresponding active callback p99 was
5.12/9.49 ms, with 11/20 measured deadline misses. These comparative
samples are headless measurements on a shared workstation. They establish
the expected higher oscillator cost and measurable timing variability.
They do not establish production real-time performance or a safe minimum
host block size.

The research VST3 passed a headless pluginval 1.0.4 smoke test at
strictness 5. No DAW acceptance is represented by this run.

## Original parity and release boundaries

- All 57 Original factory scenarios match the retained v1.4.0 captures
  byte for byte, including saved state and 50,634,240 host samples.
- Eleven Windows Release regressions passed across oscillator, sub and
  transient, voice, host SRC, audio parity, signal chain, Dual integration,
  filter quality ownership and manual filter switching. The two exact FX
  suites also passed.
- The focused HD suite passed in Windows Release and Debug. It includes
  a firmware pitch-wheel to VCO route. The Debug CRT probe observed zero
  heap operations on the tested callbacks.
- The Windows x64 research build uses VST3 class
  `ABCDEF019182FAEB4D6E547253774872`. The installed Swara XT and its presets
  were left in place.

## Primary waveform extension

The wavetable renderer analyzes each 128-point periodic ROM or RAM wave
as a piecewise-linear curve. The triangular interpolation kernel weights
its Fourier coefficients by sinc squared. The renderer blends adjacent
frames at the admitted firmware position and tapers high harmonics as
pitch approaches Nyquist. Frame analysis is bounded and cached per
oscillator. The ROM stores 8-bit samples. Continuous interpolation and
band-limiting avoid further audio quantization.

CZ and FM evaluate their phase transforms, carrier and window at 32
substeps per native sample. Vowel uses the shape's half-rate formant
advance, ROM formant curves and separate breath jitter. The local
Blackman decimator has a 12-native-sample phase delay. This is part of
these waveform renderers. The firmware control and output clocks retain
their existing rates. The coherent FM fixture measures one folded
upper sideband against a direct analytical evaluation of the same
carrier, ratio and modulation index. Dynamic and worst-cost comparisons
remain part of complete qualification.

The 8-bit Land and Dirty PWM phase operations and Crushed Sine’s held
samples retain intentional digital character. Filtered Noise and
Vowel consume a dedicated per-oscillator random stream. The original
control random stream retains its existing admitted mixer draw cadence.

## Mixer extension and factory comparison

Hard sync calculates each primary wrap from its native 24-bit phase and
places the reset on the slave's local 32-substep grid for continuous
waves. Explicit phase-bit and hold algorithms retain native reset
granularity. Vowel retains its intrinsic formant-reset policy. Complex
waves use the same local band-limiting as the primary waveform extension.

The float mixer follows the firmware's ordering for source masks, operator,
sub or transient, crush hold and final noise. AUDIO latches the first
post-operator and post-sub sample before mixer noise. Each audio random
stream has fixed-size per-instance state. The shared firmware stream
retains its admitted draw cadence. The closed VCA path advances primary
oscillators and leaves the mixer, transient, noise and sub histories
alone.

All 57 Original audition capture files and saved states matched
current main byte for byte. Audio Parity, Dual Headless and Integrated
FX report the same pre-existing frozen-reference differences as
untouched main. The HD test suite passed in Windows Release and Debug.
The Debug CRT hook observed zero heap operations in the covered audio
callbacks.

The 57-preset matched HD comparison exercised MIDI 36 and 60 for
1.5-second notes. Self-Osc Filter was the only case with an audible
Original capture and exact zero from HD. Noise = 2 produced sustained
host RMS of about 0.299 and 0.354 for the two pitches, matching Original
to within 0.001 RMS. Approval is pending for a preset policy. Live
renderer selection, state migration and the complete dynamic aliasing
and deadline qualification remain open.
