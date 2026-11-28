<!--
SPDX-FileCopyrightText: 2026 MontroneDSP
SPDX-License-Identifier: GPL-3.0-or-later
-->
# Instrument output at the DC qualification baseline

Baseline `68d28592ae46045504dc10b52a672658728ba6bc`.
The native transaction is forty samples at 20 MHz / 510 Hz.
Classic's native converter and Dual's compensation each contribute
256 samples. The host resampler contributes 128 native samples.
The reported total is 384 native samples, or 9.792 ms.

```mermaid
flowchart LR
    Mixer[HD voice and byte mixer] --> Drive[Post-mixer gain]
    Drive --> Classic[Classic input and IR3109 poles]
    Classic --> CVCA[Shared coupling, VCA, C12 output network, decimation]
    Drive --> Dual[Dual input coupling and selected SVF route]
    Dual --> DVCA[Branch coupling, V2164 cell, C14/R12, matching delay]
    CVCA --> Select[Selected bank contribution]
    DVCA --> Select
    Select -->|stable Off| Dry[Master and quality gain]
    Select -->|FX active| Q12[Round and saturate to signed Q12]
    Q12 --> FX[One in-place effect]
    FX --> DAC[Divide by 2048 and post-DAC SOS]
    DAC --> Wet[Master, quality and board gain]
    Dry --> SRC[Native queue and polyphase host SRC]
    Wet --> SRC
    SRC --> Protect[History-dependent 0.7 Hz host protection]
    Protect --> Host[Finite host samples]
```

One selected filter processes each sample. A manual switch fades
the old bank to zero, prepares the new bank while muted and restores
its gain. Shared effects and SRC retain history. Effect changes fade
the board contribution around a reset at a native block boundary.
During an Off transition with an active fade, `processClassicFx`
returns its input and the post-DAC model is reset. The board gain
still applies. Only stable Off uses the direct filter-to-gain loop.

Classic has C10 input coupling, shared coupling prior to the VCA and
C12 after it. Dual has its own input and two branch coupling networks
and a nonlinear V2164 model before the output low-pass. Its output
does not share Classic's C12. Mean removal before a VCA or a
nonlinear stage does not imply rejection after it.

## FX and full DSP board are separate paths

`SwaraXtEngine::fillInternalQueue` invokes
`BoardProcessor::processClassicFx` for either selected bank. The
function consumes the selected analog-path result, bypasses the
modeled ADC antialias network and contains no second DCF or DCA.
The signed integer input is `clamp(round(x * 2048), -2048, 2047)`.
Its output is reconstructed by `BoardPostDacFilter`. This stable
native-rate fit models the in-band magnitude of the original
four-pole low-pass and includes a unity DC trim. It omits C1.
There is no additional dry signal added by the engine.

`BoardProcessor::processBoard` is the independent complete board
implementation used by the board test and comparison targets. The
shipping instrument has no selector for it.

| Board route | Processing after ADC centering |
| --- | --- |
| Low-pass first | LP DCF → DCA → FX |
| High-pass first | HP DCF → DCA → FX |
| Low-pass last | DCA → FX → LP DCF |
| High-pass last | DCA → FX → HP DCF |
| FX only | DCA → FX |

In this path the input model has C10/R14 coupling, SOS conditioning
and unsigned floor quantization. The output model uses a different SOS
approximation and the compensated inverting R7/R15 ratio. Both output
approximations pass DC. Treat the full-board matrices separately from
the active plugin path.

The effects in `BoardEffects.cpp` replace the input samples in place.
Distortion interpolates fold and fuzz with the input. Crush masks low
bits and holds samples. Comb adds the indexed delay tap and writes
signed quantized feedback, with positive or negative polarity. Delay
variants add filtered or raw delayed taps, some with feedback. Ring
modulation and pitch each use their own integer blend. Looper
record/playback uses offset-binary delay storage and can continue
without a held key. Rounding, signed floor shifts, saturations and
table asymmetry can all generate a mean at the FX output. A negative
one-code value multiplied by positive sub-unity feedback and floored
can reproduce itself indefinitely. Replacing this arithmetic would
change the original effect.

## Protection and lifecycle

The host SRC reconstructs already gained native audio. Its DC gain
passes steady offsets. Changes in gain, board routing or filter
selection can shift recent DC content into audible transients.

At `SwaraXtEngine::process`, any active Dual selection, active effect
or board tail reloads the host protection counter. The counter
covers the SRC history plus 250 ms. Classic FX-Off can bypass the
host pole once the counter expires. The host pole resets as it
disengages and starts from zero on re-engagement.

`applyEmergencySilence` on CC120 clears sounding board memory,
the Dual FIFO, post-DAC state and native lookahead. It preserves
the SRC's past support and the selected analog bank histories.
It resets the host blocker and arms an emergency window. During
that window the render loop bypasses the blocker and admits the
remaining SRC output. The bypass lasts by counter, including
samples from a subsequent same-window note. This is a reachable
protection-policy exception. Its emitted magnitude and effect on
retriggering require a complete host timeline. CC123 follows the
release path and is a distinct case.

Dormancy is entered after voice/board eligibility, native SRC
drainage and host pole drainage. During final DC drainage the
pole consumes explicit zeros. Settlement is checked at 1e-7
with a 25-second backstop. Dormant output is exact digital zero.
Recorded replay, active loop recording and ongoing tails can keep
the engine awake. Reset and reprepare can collapse history at an
explicit lifecycle boundary. Their treatment is distinct from
continuous rendering during control edits.
