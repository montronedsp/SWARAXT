# SWARA XT FM-1

*Hybrid Monosynth & Sequencer — Alternative Firmware by MontroneDSP.*

![SWARA XT for FM-1 wordmark and the Amber startup screen](firmware/fm1/docs/artwork/fm1-hero.png)

SWARA XT brings MontroneDSP's Shruthi-derived hybrid synthesis architecture to the M-VAVE FM-1, transforming the compact hardware into a deeply expressive monophonic synthesizer with nonlinear filtering, integrated sequencing, extensive modulation and creative effects.

Developed specifically for the FM-1 hardware, the firmware combines original digital synthesis character with sophisticated analogue circuit modelling.

**Version 1.0.0-rc.2 · Hardware qualification pending**

[Download SWARA XT FM-1 1.0.0-rc.2](https://github.com/montronedsp/SWARAXT/releases/download/fm1-v1.0.0-rc.2/SWARA-XT-FM1-1.0.0-rc.2.fwsc) · [Release notes, checksums and source](https://github.com/montronedsp/SWARAXT/releases/tag/fm1-v1.0.0-rc.2)

This pre-release is for the M-VAVE FM-1. Host and target-build checks passed. Physical qualification of this firmware is pending.

[Installation and compatibility guide](firmware/fm1/docs/FLASHING.md) · [SWARA XT for desktop](https://www.montronedsp.com/products/swara-xt/)

## Synthesis

Blend two digital oscillators for thick basses, resonant leads and metallic tones. Each oscillator offers analogue-style waveforms, CZ phase distortion, linear FM, 18 wavetables, pulse-width and crushed shapes, filtered noise and vowel formants. The oscillators have independent model, timbre and tuning controls. Mix them with any of 14 operators, including hard sync, ring modulation, XOR, folding and alternating oscillator patterns. Add noise or choose from 11 sub-oscillator and transient shapes.

The voice plays monophonically with last-note priority. Velocity can shape the response through the envelope and VCA path or be routed to other destinations. With two notes held in Duo mode, oscillator 1 takes the older pitch and oscillator 2 takes the latest.

### Classic IR3109

The Classic path is a schematic-derived, IR3109-inspired four-pole low-pass filter. A nonlinear feedback solver gives resonance its character, while the model includes the VCA and surrounding circuitry. The FM-1 calculates the circuit digitally using oversampled, fixed-point DSP designed for its embedded processor. Classic is selected at startup. The FILTER page also offers a Dry path.

### Modulation

Two ADSR envelopes, two LFOs and a 12-slot modulation matrix give every patch room to move. LFOs can run freely or follow tempo divisions and offer free phase, reset, looped-envelope and one-shot modes. Send a step value to cutoff, velocity to oscillator timbre or an LFO to a delay control. USB and TRS MIDI input support notes, velocity, pitch bend, channel pressure, sustain, mod wheel and assignable controller sources.

## Sequence, arpeggiate and play

Program up to 16 steps with notes, rests, ties, velocity and a modulation value on each step. Adjust gate length, division, rotation and groove. Use **Seq** for a stored melody, **Step** for modulation while you play the pitch, or **Arp** to turn held notes into a pattern with selectable directions, octave range and rhythm.

Randomize pitch, velocity, events or step values separately, or generate a new pattern and undo it if you prefer the original. The pitch lane supports Legacy MIDI notes, Linear CV-style pitch, Scale degrees and Quantized CV with built-in tunings. These are internal pitch modes. **Sequence Lock** keeps your pattern in place as you audition sounds.

Run the internal clock at 40–240 BPM or follow incoming USB or TRS MIDI clock in Auto. MIDI Start and Continue begin at the top, and Stop releases the sequence. Optional USB sequence MIDI is available in Legacy and Quantized modes.

## Effects

The 16 **board effects** cover distortion, bit crushing, positive and negative comb filters, ring modulation, several delays, a looper and pitch shifting. The Fine board includes ordinary delays with selectable HD and Legacy modes. HD uses full-rate 44.1 kHz storage, and Legacy retains the textured earlier delay sound. Each program exposes two controls that can also be modulated.

The independent **Clouds-derived stereo reverb** adds a spacious, moving tail. Set Mix, Decay and Damping from its own page. It can run with the board effects bypassed or take their output, so a dub repeat or crushed signal can bloom into the stereo field.

## Sounds and patterns

Browse **56 factory sounds** including the original Shruthi programs, Extra sounds and MontroneDSP programs. INIT, Amber Bass and Glass FM are also included. There are **128 user sound slots** and **64 user sequence slots**.

Press **SAVE** to choose a sound or sequence slot, name it and confirm. For a quiet save, stop the transport and external clock and release notes and sustain. The screen identifies anything still holding the write. Occupied slots ask for a second confirmation. Sounds save both effects, including HD or Legacy and every Clouds control. FX LOCK keeps your current effects when you load another sound. GLOBAL preferences save automatically at idle. Wait for the G indicator to clear before switching off. If the library contains incompatible previous firmware data, first verify a complete backup and use the explicitly confirmed Initialize User Library operation in GLOBAL → SYSTEM. See the [control guide](firmware/fm1/docs/F12-CONTROLS.md).

## The Amber interface

These are native 240 × 240 captures from the Amber interface, produced using the firmware display code in the host renderer.

<table>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/startup.png" width="240" alt="Amber sunrise startup screen"><br>Startup</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/performance.png" width="240" alt="Performance screen showing Flo bass, note F3 and filter controls"><br>Performance</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/preset-browser.png" width="240" alt="Shruthi sound bank with Flo bass highlighted and Sequence Lock on"><br>Preset browser</td>
  </tr>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/oscillator-1.png" width="240" alt="Oscillator 1 set to analogue saw"><br>Oscillator 1</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/oscillator-2.png" width="240" alt="Oscillator 2 set to Linear FM with ratio and fine controls"><br>Oscillator 2</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/mixer.png" width="240" alt="Mixer showing balance, sub level, noise and sub shape"><br>Mixer</td>
  </tr>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/filter.png" width="240" alt="Classic IR3109 filter page with cutoff and resonance"><br>Classic IR3109</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/envelope-1.png" width="240" alt="ADSR controls for Envelope 1"><br>Envelope 1</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/envelope-2.png" width="240" alt="ADSR controls for Envelope 2"><br>Envelope 2</td>
  </tr>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/lfo-1.png" width="240" alt="LFO 1 on a free-running triangle wave"><br>LFO 1</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/lfo-2.png" width="240" alt="LFO 2 triangle with a tempo division"><br>LFO 2</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/modulation-matrix.png" width="240" alt="Modulation matrix routing CC4 to oscillator 1"><br>Modulation matrix</td>
  </tr>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/step-sequencer.png" width="240" alt="Running 16-step sequence with note events and controller values"><br>Step sequencer</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/arpeggiator.png" width="240" alt="Arpeggiator playing through an upward pattern"><br>Arpeggiator</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/clock.png" width="240" alt="Sequencer clock page showing tempo, length, division and feel"><br>Clock and groove</td>
  </tr>
  <tr>
    <td align="center"><img src="firmware/fm1/docs/artwork/board-effects.png" width="240" alt="Delay Dub board effect in Fine mode"><br>Board effects</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/clouds.png" width="240" alt="Clouds reverb with mix, decay, damping and enable controls"><br>Clouds reverb</td>
    <td align="center"><img src="firmware/fm1/docs/artwork/midi-settings.png" width="240" alt="Global MIDI settings with Omni input, Auto sync, tempo and click"><br>MIDI settings</td>
  </tr>
</table>

The banner and startup artwork use the [Midnight Gold skin assets](resources/Skin/MidnightGold/README.md) by MontroneDSP and Émilie Gillet, under [CC BY-SA 3.0](LICENSES/CC-BY-SA-3.0.txt).

## Hardware and installation

This firmware is being developed for the **M-VAVE FM-1**. Earlier builds were exercised on hardware fitted with the **UC25HQ80** flash chip. The source also recognizes the **Puya P25Q80**. See the [installation and recovery guide](firmware/fm1/docs/FLASHING.md) for the qualification status and backup procedure.

## Open source and credits

The combined firmware is licensed under the **GNU GPL version 3 only**. Individual components retain their own notices, including the MIT-licensed Clouds DSP. See the [firmware license](firmware/fm1/platform/LICENSE), [source provenance](firmware/fm1/docs/LICENSE_PROVENANCE.md) and [platform credits](firmware/fm1/platform/LICENSING.md).

Thanks to Émilie Gillet and the original Shruthi and Clouds projects, to the Dinghy, Felucca, SLOOP and OberVave contributors, and to the FM-1 firmware community. SWARA XT for FM-1 is an independent MontroneDSP project with no affiliation with M-VAVE or Mutable Instruments.

[MontroneDSP website](https://www.montronedsp.com)
