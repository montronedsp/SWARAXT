# Changelog

## 1.5.2 (Unreleased)

- Refine Classic IR3109 pole saturation and self-oscillation tracking across Eco, Normal and High.
- Add optional Ultra feedback in Global. It defaults to Off and works independently of filter quality.
- Stabilize cutoff readback when restoring saved projects.

## 1.5.1

- Add Universal 2 macOS builds for AU, VST3 and Standalone, with a staged native qualification workflow.
- Preserve the Classic audio path and public factory bank while adding native macOS compatibility and once-per-host-process startup showcase handling.
- Align Windows and Linux package metadata with the 1.5.1 build.

## 1.5.0

- Fine FX brings the sixteen board programs to the host rate with floating-point processing and seven full-rate HD delays. New instances start with Fine selected and FX Off.
- The FX page retains the Legacy board for its original texture. Projects and user presets saved before renderer selection restore Legacy.
- The 45-program factory bank opens with Default, woice and noleleva. Five Seq-160 presets follow Flo bass. Follow! has been retired from factory browsing.
- Global brings engine selection and Classic filter quality together.
- Classic IR3109 is now the sole public filter. Older Dual SVF projects and presets open in Classic with their other settings intact. Their original Dual SVF sound is retired from the public edition.
- Refined About text and retained five decorations and the MontroneDSP wordmark.
- The first interactive editor opening in a host session introduces SWARA XT PRO with its official product artwork.
- Random Notes and Random Seq retain step 1 as the pitch anchor. Scale randomization measures tuning intervals from that degree.

## 1.4.2

- Share the Classic IR3109 cutoff coefficients across all four stages and streamline the existing production OTA path.
- Reduce Windows Classic cutoff and resonance solver overhead while preserving the original circuit calculations and recovery behavior.
- Preserve the existing sound, quality modes, latency, presets and project compatibility.

## 1.4.0

- Refined the schematic-derived Classic IR3109 and Dual Analog SVF v03 models and qualified their behavior against independent references.
- Improved output conditioning and DC management across the analog and board-effects paths. Retired terminal state at the established boundaries while preserving audible tails, feedback state, and retrigger behavior.
- Defined the signed fixed-point arithmetic domains used by adapted Shruthi code, preserving AVR rounding and byte wrap.
- Consolidated tuning, sequence snapshot, and preset restore ownership. Removed redundant production state and kept the host-clock observation counter in test builds.
- Avoided copying the published microtuning table when the selected slot stays continuously protected.
- Evaluated independent Classic interpolation phases together and skipped exact zero terms in the shipping FIR decimator. Preserved ordered accumulation, deterministic output, and latency.

## 1.3.3 — 2026-11-21

- CC 120 All Sound Off kills the HD amplitude envelopes and clears panic-owned host-path stores without a release tail.
- Recorded board-looper content is preserved across CC 120; playback stays stopped until the play control changes.
- Emergency-silence and MIDI authority regressions cover host-output silence, sustain/modulation panic, delay feedback, and audible Note On recovery.
- Product and package metadata identify SWARA XT 1.3.3.

## 1.3.1 — 2026-11-06

- Sequencer GUI source consolidation: shared widgets, oscillator/modulation/sequencer panels in dedicated translation units.
- Realtime engine consolidation: bounded queue-fill loop and held MIDI-release retry extracted from process().
- Shruthi-port compiler-warning cleanup: unused-variable annotation, comment-block correction, explicit cast, scoped diagnostic suppressions.
- Diagnostic macro isolation: manual-switch capture gated behind debug-taps guard.
- Removal of redundant Classic filter cascade; production path through Ir3109BoardCore only.
- Restoration of native-runtime and production regression coverage.
- Corrected Compact pitch-mode references and invalid-mode fallback documentation.

## 1.3.0 — 2026-11-04

- Align product and qualification package metadata for the feature-frozen 1.3.0 candidate.
- Native release qualification remains required before publication.

## 1.2.3

- Public Windows x64 and Linux x86_64 VST3 and Standalone release.
- 57 factory programs, including 40 official Shruthi patches.
- Native filter ENV/LFO controls, a 12-slot modulation matrix, and 16 DSP-board effects plus Off.
- Adriatica Next typography, five skins, fourteen decorations, and two manufacturer marks.

## 1.2.2

- Public Linux x86_64 release with VST3 and Standalone packages.

## 1.1.0

- Public repository and build workflow standardization.
- Preset/program selection no longer changes on editor open/close or ordinary MIDI notes.
- Filter CPU optimizations with High / Normal / Eco quality preference (default High).

## 1.0.0

- Initial Swara XT VST3 and Standalone codebase.
- Shruthi-derived monophonic voice at its native render cadence.
- Circuit-derived resonant four-pole filter and streaming host-rate conversion.
- Regression suites for timing, initialization, filtering, state, and instances.
