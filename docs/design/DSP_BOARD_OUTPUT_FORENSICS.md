<!--
SPDX-FileCopyrightText: 2026 MontroneDSP
SPDX-License-Identifier: GPL-3.0-or-later
-->
# Shruthi DSP board signal path

The board has a physical output DC zero. C1 is a 4.7 µF series capacitor
between the output amplifier and jack network. The existing SWARA XT
post-DAC model has unity DC gain.

## Evidence

The [published PDF](https://pichenettes.github.io/mutable-instruments-diy-archive/static/schematics/Shruthi-DSP-v02.pdf)
has a v02 filename and a v03 title block. Its output stage agrees with
the pinned [v03 schematic and PCB](https://github.com/pichenettes/shruthi-1/tree/56bfe78a27cd7430ab4531439d4efc2834353b17/dsp/hardware_design/pcb).
Both Eagle 5.9 binaries were converted with
[eagle-exhumer a3ae95b](https://github.com/z2labs/eagle-exhumer/tree/a3ae95b111edb990558828e0bb9f7ec775309913).
The converter cross-checked 234 pads and 62 nets. The schematic and PCB
had zero unmatched, renamed, split or merged nets. The assembly archive
links the original [BOM](https://docs.google.com/spreadsheets/d/1kc6kZUx2TrLdjsqb0xLalznvZ1t1m9vvzFVOKj1h49w/pub?output=csv),
whose PCB row still says v0.2. Part values below use the v03 connectivity
and corroborating BOM rows. The BOM marks R1 and R2 as optional 10 kΩ pots.

## Inputs and sampling

- J4 pin 1 carries the oscillator PWM through C10 (4.7 µF) and R14
  (100 kΩ). J1 passes external audio through optional R1, C6 (4.7 µF)
  and R12 (10 kΩ). Each branch enters IC2A's inverting input, biased at
  nominal 2.5 V by R4/R5 (10 kΩ each) and C2/C3 (100 nF each).
- R6 (100 kΩ) and C33 (68 pF) are in parallel in feedback. With ideal
  sources and op amp, the two passband gains are −1 and −10. The digital
  input high-pass corner is 0.339 Hz and the external branch is 3.39 Hz
  for negligible pot source resistance. The summer pole is 23.4 kHz.
- IC1A–D are unity-gain Sallen–Key stages. Each tuple is
  `(series R1, series R2, feedback C, shunt C)`: A is
  `(47k R8, 3.3k R9, 10n C4, 1n C7)`, B
  `(39k R16, 3.9k R17, 10n C17, 220p C15)`, C
  `(12k R19, 4.7k R18, 10n C18, 220p C12)`, and D
  `(47k R11, 18k R10, 10n C5, 10p C8)`.
  Each ideal section has denominator
  `1 + s(R1+R2)Cshunt + s²R1 R2 Cfeedback Cshunt`.
  The PDF labels this eight-pole network 15 kHz with 3 dB ripple, and
  the [board notes](https://pichenettes.github.io/mutable-instruments-diy-archive/shruthi/dsp/)
  describe it approximately as 16 kHz.
- IC1D drives IC5 ADC0 on BRICKWALLED. The firmware selects AVCC and
  left alignment and reads ADCH. AVCC is the nominal 5 V supply and
  AREF has C27 (100 nF) to ground. An ideal midrail sample is code 128.
  Q1 is 20 MHz and Timer 2 operates in phase-correct PWM at 20 MHz / 510.

## Sample and DAC domains

The [original DSP firmware](https://github.com/pichenettes/shruthi-1/tree/56bfe78a27cd7430ab4531439d4efc2834353b17/dsp)
maps ADC code `u` to signed Q12 via `16(u-128)`, applies DCF/DCA and
one in-place effect, then writes offset-binary code `x+2048` to the
output buffer. DCA precedes FX, with DCF before DCA or after FX according
to the mode. DCF is omitted in FX-only mode. Distortion, crush, signed
feedback, ring modulation, delays, looper and pitch shifting use distinct
integer update rules. A zero-mean input alone cannot guarantee a zero-mean
post-FX stream.

IC4 MCP4921 receives SPI from IC5 and LDAC is grounded. The normal write
prefix `0x70` selects the buffered external reference, gain 1 and
active output. REFA connects through R26 (100 kΩ) to VCC. An ideal DAC
produces `Vref * code / 4096`, with zero digital signal near Vref/2.
Actual reference droop, near-rail behavior and absolute voltages require
hardware measurement. [MCP4921 datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/21897B.pdf).

## Reconstruction and output coupling

IC2B and IC2C are unity-gain Sallen–Key sections in series with
`(33k R20, 2.2k R21, 10n C19, 470p C16)` and
`(39k R23, 4.7k R22, 10n C20, 33p C14)`. The PDF calls this a
four-pole 19 kHz Chebyshev with 3 dB ripple. IC2D inverts around the
VCC/2 reference with R15 (22 kΩ) in and R7 (10 kΩ) in feedback.
Small-signal gain is −10/22. R13 (68 Ω) is between that op amp and
C1. C1's other terminal is tied to R3 (100 kΩ to ground) and the
hot end of R2. The wiper goes to J2 tip. The [TLV2474 data
sheet](https://www.ti.com/lit/ds/symlink/tlv2474.pdf) supplies the op
amp's finite bandwidth and swing. The small-signal derivation uses
ideal closed-loop output impedance in series with the explicit R13.

The capacitor leaves the jack's settled voltage at ground for a
constant DAC code. It does not suppress the leading edge of a DC
step. At the top of the pot or with the pot bypassed, let `R` be
the parallel combination of R3, the installed pot if any, and the
external input resistance. Then the corner is
`1 / (2 π C1 (R13 + R))`. For a bypassed pot and high-impedance
load it is 0.3384 Hz. With an unloaded 10 kΩ pot it is 3.6972 Hz.
The corner increases as the load decreases. The jack impedance is
frequency and pot-position dependent. There is no single nominal
load in the design files.

There is one C1 after the combined effect output. SWARA XT's
production FX chain is a hybrid extension. It takes Classic or Dual
analog-model output, converts directly to Q12, runs the effect
algorithms and applies an in-band reconstruction SOS. An FX output
coupling model belongs after that reconstruction. Its state must
remain separate from the filter bank capacitors. It cannot replace
final safety protection merely by existing at an upstream boundary.
