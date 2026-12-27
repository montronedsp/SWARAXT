# SWARA XT architecture

SWARA XT adapts the Shruthi voice and control model to a JUCE processor, with
native-rate synthesis, selectable filter paths and host-rate output conversion.

## Processing pipeline

`Source/Plugin/PluginProcessor.*` owns APVTS, `ParameterCache`, `SequenceState`,
`SwaraXtEngine`, preset metadata and host serialization. It captures host
transport and passes an admitted control cohort, MIDI and output buffer to the engine.

```mermaid
flowchart LR
  Host[Host MIDI / parameters / transport] --> Processor[PluginProcessor]
  Processor --> Voice[Part / Original or HD synthesis and mixer]
  Voice --> Bank[Selected filter / VCA]
  Bank --> FX[Legacy board and post-DAC or unmastered Fine input]
  FX --> Gain[Quality and board gains / Legacy and dry master]
  Gain --> SRC[Native-to-host rate conversion]
  SRC --> Fine[Fine board / response / master when selected]
  Fine --> DC[Host DC protection]
  DC --> Output[Host output]
  Editor[Editor / panels] <--> Processor
```

The native clock is `20,000,000 / 510` Hz, approximately 39.216 kHz. Firmware
transactions contain 40 native samples; a host callback may consume part of a
transaction or several transactions. The engine schedules MIDI and transport
against this timeline and converts native output to the host rate. Host rates
accepted by `supportsHostSampleRate()` are 8–384 kHz.

`PatchBridge` translates cached public parameters into firmware patch/system
fields, including the public 0–127 to firmware 0–63 Sub/Noise mixer conversion.
The adapted voice in `Source/Engine/ShruthiPort` shares one firmware control
transaction across Original and HD. Both paths use the same pitch, envelopes,
LFOs and modulation destinations. Original retains the byte-domain mixer and
converts its output to bipolar float at the audio ring read. HD sends a
floating-point oscillator and mixer signal through the ring. Both feed the
same analog filter paths. The downstream board effects retain their own
quantization. Dedicated filter envelope and LFO depths coexist with the
twelve-slot modulation matrix.

The `synthesis.hd` parameter requests the renderer. The audio thread switches
at a native block boundary when the ring is empty and the input gain is at
zero. It can adopt the new renderer directly at a silent boundary.

## Classic IR3109

Classic uses `SwaraXtFilter::processInstrumentSample()`, `FilterRateConverter`
and `Ir3109BoardCore`, including CV reconstruction, nonlinear poles, coupling,
VCA and converter history. High, Normal and Eco select its processing quality.
Firmware cutoff/resonance and the Classic key-tracking trim feed this path.

Historical Analog-SVF-v03 research is retained in the
[Dual SVF board notes](design/DUAL_SVF_ANALOG_BOARD_FORENSICS.md).

## Shared output, latency and dormancy

The selected post-VCA signal feeds one of two mono FX paths. Legacy uses the
native fixed-point board and post-DAC response, followed by master gain and
host conversion. Fine sends the unmastered signal through the same converter,
then uses a floating-point board, a rate-matched Chebyshev response and a
four-millisecond master ramp. FX Off bypasses both boards.

Fine selects HD processing for the three standard free delays and four
synchronized delays. The audible tap uses four-point Lagrange interpolation.
The independent feedback tap uses convex linear interpolation. Delay and looper
memory is prepared at the host rate and invalidated by cursor and age on reset.
FX changes reuse the native program fade. A change involving Fine waits for
the faded SRC history and old Fine output to settle before adopting the new
route. There is one converter timeline and one output protection stage.

Classic FX-Off can bypass the 0.7 Hz host blocker. Active effects and their residual output keep it engaged.
CC120 clears sounding filter, FX and converter history while keeping the SRC
phase. The last conditioned host sample decays over one millisecond. CC123
uses the normal envelope release.

Classic uses cascaded 2× allpass halfbands around the oversampled circuit.
At host rates at or above native, a 2× allpass stage
and short fractional FIR add eight native samples. The adaptive FIR below
native adds 128. The processor reports 14 or 134 native samples as the
ceiling of the host-sample equivalent. At 48 kHz it reports 18 samples.
Group delay varies with frequency and converter history drains separately
from the reported latency.

The previous linear-phase architecture is available for engineering
comparison through `-DSWARA_RATE_RESEARCH_VARIANT=A`. Its 256-sample
Classic compensation and 128-sample host FIR are retained with their
historical reference values. The native firmware clock, circuit rates and
solver limits are shared by both builds.

Production preserves firmware transactions and the rate converter timeline
through silence. The engine can skip work where the selected circuit and its
input are exactly zero, and consume silent SRC history while advancing the
converter. Active FX and audible tails continue to render. For eligible
terminal FX bias, the engine requires a closed VCA, settled controls and an
exactly constant live SRC history before feeding the constant to the host DC
blocker. Complete engine dormancy is available to legacy comparison tests.

## Control admission, sequencing and MIDI

`processBlock()` makes one non-waiting `stateUpdateGate_` admission attempt and
holds successful admission through engine rendering. A busy gate retains the
previous working control cohort, including tuning. State writers acquire the
publication lock before waiting for this gate. The callback takes no
control-side mutex. The [state ownership and publication
design](design/STATE_OWNERSHIP_AND_PUBLICATION.md) details these boundaries
and the tuning, restore and voice handoffs.

`SequenceState::capture()` similarly makes one `atomic_flag` attempt, copies
the guarded sixteen-step payload and revision, then releases. The acquire and
release on the gate synchronize the ordinary payload fields. The engine reads
independent arpeggiator automation through its separate atomic scalar. Failed
audio capture retains the previous sequence. Control-side writers may wait.

`Part` owns sequencer/arpeggiator playback and clocks. LEGACY uses integer
notes, LINEAR continuous CV, SCALE signed tuning degrees, and QUANTIZED CV
quantizes continuous pitch without rewriting stored CV. Pitch randomization keeps physical step 1 as the anchor across rotations. Scale candidates qualify by their actual interval from that degree. The admitted INPUT
TUNE mode reaches `Part` before same-callback MIDI dispatch.

MIDI output uses fixed-capacity scheduling and explicit note/channel ownership.
Failed release admission retains a bounded retry obligation; transport and
release/reprepare paths request cleanup. Delivery still requires host processing
callbacks. LEGACY and QUANTIZED CV emit MIDI notes, the latter rounded to the
nearest 12-TET note; LINEAR and SCALE stay internal.

GUI notifications are separate from sequence snapshots. The independently
owned listener hub coalesces `pending`/`armed` with sequentially consistent
handshake operations, schedules message-thread delivery and serializes listener
removal with delivery. Queued callbacks own the hub rather than `SequenceState*`.

## Tuning and import

`cmake/BuiltinTunings.cmake` is the ordered 37-entry factory catalog.
`EmbedBuiltinTunings.cmake` converts SCL sources to embedded SWT data at build
time; the original six indices are preserved. SCALE, QUANTIZED CV and INPUT
TUNE share one active tuning and quantizer, including non-octave periods.

`PluginProcessor::importTuningFile()` reads and validates on a control thread,
with a 256 KiB limit per file. Standard SCL import interprets integer pitches
as ratios and decimal pitches as cents. Optional, explicitly selected KBM data
provides repeated mapping patterns, middle/reference anchoring, formal period
and unmapped keys. Existing SWT import remains available. Legacy Scala parsing
is retained for compatible build-time conversions. Engine publication supports
up to 256 interior pitches plus the period; keyboard mapping and voice range
remain constraints. Conversion/publication failure preserves the active tuning.

`PublishedTuning` is fixed-capacity audio data. Three engine-lifetime slots
separate publication, audio latching, retirement and control-side query claims.
Writer admission and slot protection prevent reuse while readers hold a slot.
The callback copies an adopted table into stable audio-owned storage used by
`Part`. Serialized tuning bytes have separate control-side synchronization;
the callback does not parse files or own their lifetime.

## Presets and state

State schema 4 keeps the historical FILTER_SELECTION record shape. A present
record must specify all seven validated fields; malformed and duplicate records
reject transactionally. A valid historical record is consumed before parameter
publication. Saves carry the canonical Classic selection, and a missing record
also implies Classic. The fixed filter.model parameter preserves the existing
host parameter index and normalized domain.

Projects retain APVTS parameters, sequence/workflow metadata, Classic quality,
preset identity and embedded tuning data. Musical presets preserve the
instance's processing quality even when a legacy file carries a quality field.
Explicit quality selection updates the persistent default for new processors.
With no saved preference, new instances use Eco. New plugin instances start
in HD. Factory browsing preserves the renderer, and a legacy host state
without `synthesis.hd` restores Original. New host states and user presets
restore the renderer they contain. A project restores its own Classic quality.
Legacy projects without a quality field restore Normal. Project restoration
leaves the persistent quality preference intact. Sequence Lock protects the
existing sequence-related state. The appended `fx.renderer` choice defaults to
Fine on fresh instances and remains selected through factory browsing and
FX Off. A historical state or user preset without the choice restores Legacy.
Explicit renderer values restore through the same transaction as the patch.
Delay and loop histories are transient.

`StateWriterScope` serializes writers. Restore validates and stages incoming
data, reserves tuning publication before mutation, then applies APVTS,
sequence, quality and metadata under `BulkPublicationScope`. Recoverable
validation and admission failures reject before mutation. On builds with
the JUCE restore-completion boundary, a parameter or sequence notification
failure can leave controls needing a refresh while the prepared cohort is
completed. Listener side effects remain observable. The void host restore
API records its result internally. Legacy handling and checked fallback
decisions live in `restoreState()`.

While bulk publication is active, reentrant saves return the committed
pre-transaction blob and metadata. Completed saves serialize accepted live
state. User-preset writes use same-directory temporary files with checked
publication; metadata completion is generation-checked. Serialization and
filesystem operations belong off the audio thread.

## Interface

The FILTER module presents five Classic IR3109 controls. Global groups Voice,
Input Tune, Engine and Classic quality alongside Master and Glide. The quality
strip and right-click entry share the same processor setting. Mixer holds
the post-mixer gain attachment and the twelve-slot matrix. Three slots appear
per page, and slot 12 scales its depth with Mod Wheel.

The first interactive editor can claim the SWARA XT PRO showcase. Its GUI
timer and embedded vector artwork are independent of audio and preset state.

The editor scales one layout to three sizes. Five skins share embedded
fonts and artwork through the skin asset cache. Midnight Gold is the default
when a skin preference is absent. Pastel uses solid lettering and warm
diamond facets for the embedded manufacturer mark. Size, skin, colours,
decorations and custom artwork use local UI preferences independently of
project and preset state.
`SwaraXtSkinEditor` is a separate palette preview/edit/save/load utility.

## Platform builds and real-time boundaries

CMake 3.22+ and C++17 build VST3 and optional Standalone; Apple builds also add
AU. Skin Editor and test targets have separate build options. Windows/macOS use
JUCE 9.0.1 at `e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8`; the Linux
engineering configuration uses JUCE 9.0.4 at
`3fb5cbc0340758596dac39f7c8de47d562b4896e`. Linux validates the pristine
input and generates its compatibility sources in the build tree. Dependencies
and release/development presets are described in [BUILDING.md](../BUILDING.md).

Steady audio work uses fixed storage and bounded operations. Parsing,
serialization, file I/O and control-thread waits are outside that contract.
Native 40-sample bursts and bounded reset/recovery costs still require measurement
against host deadlines. Regression coverage spans voice/parity, production filters,
latency/SRC, modulation/MIDI, sequencer, tuning/import, state publication,
dormancy and GUI lifecycle. Native validation and sanitizer configurations are
opt-in engineering checks, separate from ordinary product builds.
