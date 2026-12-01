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
| Mixer operator 0 | SUM | Supported. |
| Mixer operators 1–9 | Sync, Ring Mod, XOR, Fuzz, Crush 4, Crush 8, Fold, Bits, DUO | Unsupported. |
| Mixer operators 10–13 | Ping Pong 2, Ping Pong 4, Ping Pong 8, Ping Pong Sequence | Unsupported. |
| Sub types 0–5 | Square, Triangle and Pulse at each of the two sub octaves | Unsupported when the effective sub level is nonzero. |
| Transient types 6–10 | Click, Glitch, Blow, Metallic, Pop | Unsupported when the effective transient level is nonzero. |
| Noise source | Mixer noise level or noise modulation | Unsupported when the effective level is nonzero. |
| Effects | FX Off and existing post-filter effects | FX Off is the primary audition path. Active effects retain the 12-bit firmware processing boundary. |

Unsupported combinations mute the whole native input block. The
firmware control transaction and existing analog tails continue. A preset
that activates an unsupported shape, non-SUM operation, sub/transient or
noise may therefore produce silence. Fresh HD instances start on the
existing Pulse Lead factory patch. Select Pulse Lead from the preset menu
if a saved project opens on an unsupported sound. For a custom audition,
choose both oscillator shapes, select SUM, set sub and noise to
zero, and disable matrix sends to sub and noise. Start with FX Off.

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
unsupported selection and panic/retrigger with Classic and Dual across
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
