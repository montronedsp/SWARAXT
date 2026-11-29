# State ownership and publication

This document compares main revision `175739c671859b84334a47845748b960058ba6f6`
with the CLEAN implementation. The [CLEAN audit](../audits/CLEAN_ARCHITECTURAL_CONSOLIDATION.md)
records the decisions, retained mechanisms and qualification evidence.

## Sequence payload

`SequenceState` owns the editable and serialized sequence. Its payload gate
coordinates ordinary writers and audio capture. `SwaraXtEngine` owns the
last applied snapshot and revision for audio. `Part` owns cursor, clocks,
MIDI note obligations and the installed playback inputs.

```mermaid
flowchart LR
    UI[Editor / state restore] --> Writer[Control writer]
    Writer --> Gate[Sequence payload gate]
    Gate --> Payload[Ordinary SequencePayload and revision]
    Parameter[Host ARP automation] --> Arp[Independent ARP scalar]
    Payload --> Capture[One audio capture attempt]
    Capture --> Applied[Engine applied snapshot]
    Arp --> Applied
    Applied --> Part[Part playback and MIDI]
    Writer --> Hub[Listener hub after gate release]
```

| State | Writers | Readers and synchronization |
| --- | --- | --- |
| `payload_.length`, `rotation`, `grooveTemplate` | Scalar setters, whole-state store, draft commit | `capture()` and `loadUnlocked()` under the payload gate. |
| `pitchMode`, `freePitchReady`, `scaleReady` | Whole-state store and draft commit | Same gated paths. Normalization precedes commit. |
| `steps`, `freePitch`, `scaleDegree` | Step setter, whole-state store, draft commit | Same gated paths. The arrays contain 16 elements each. |
| `revision_` | Gate entry and exit, injected rollover test | Audio captures the tag under the gate. An admitted snapshot with the same revision can still carry a changed payload after unsigned wraparound. |
| `arpPattern_` | Explicit ARP edit, full store, and gate-independent host parameter callback | Standalone release/acquire scalar. Audio also reads it independently during control adoption. Draft commit leaves it alone, even when the edit overlaps host automation. |

The constructor initializes the default state through the ordinary store path.
A control mutation can wait for admission. It stages a draft, normalizes it
and commits under the guard. A throwing mutator leaves the old payload and
may advance its revision. A successful editor mutation notifies listeners
after leaving the gate. Off-audio readers retry capture and yield. Audio
calls the gate once and retains the previous complete result if busy. The
engine compares the complete sequence payload when revisions match, leaving
the independently loaded ARP value outside this comparison.

A held restore reset intent needs a newly captured sequence before a callback
can adopt the new cohort. The processor passes neither the reset nor new
controls to the engine when the sequence is busy in that case. An ordinary
sequence edit permits audio to continue using the previous snapshot.

The listener hub has a different lifetime from the payload. Message-thread
callbacks hold a shared hub. Its sequentially consistent pending/armed
handshake coalesces requests and closes the delivery/arming race. The hub
lock serializes listener removal and delivery. Listener test counters do not
publish payload.

```mermaid
flowchart LR
    subgraph Before
        GateA[Payload gate] --> Atomics[54 atomic fields and atomic revision]
        Atomics --> CopyA[Field-by-field capture and edit copies]
    end
    subgraph CLEAN
        GateB[Same payload gate] --> Aggregate[One ordinary payload and revision]
        Aggregate --> CopyB[Shared aggregate copy]
    end
```

A successful acquire pairs with the
preceding release of that gate. Rejected audio admission reads neither field.
Taking an address for a scalar edit leaves the first access to the guard.
`SequenceSnapshot` adds the ARP value loaded once from the independent atomic.
The engine copies its previous snapshot only when there is no sequence or
capture is busy. Both representations use the same unsigned revision updates.

The positive RC11 model includes competing writers, tag reuse and an
independent ARP producer. Removing the audio gate or weakening its acquisition
produces an ordinary data race. A negative model that writes ARP from an
ordinary edit loses the automated value. Focused native fixtures exercise
real overlap, rollover, throwing mutators, notifications and restore intent.

## Tuning reclamation and installed state

```mermaid
flowchart LR
    Parse[Control-side decode and prepare] --> Reservation[Single writer reservation]
    Reservation --> Slots[Three reusable slots]
    Slots --> Observe[Audio observes and latches]
    Observe --> Stable[Stable audio-owned table]
    Stable --> Consumers[Part scale, quantizer and MIDI inputs]
    Slots --> Claims[Off-audio claim then recheck]
    Reservation --> Bytes[Serialized bytes under control mutex]
```

1. A reservation parses the table, prepares its fixed-capacity audio data and
   stages serialized bytes off audio. `tuningWriteBusy_` admits one writer.
   The reservation owns that admission until publish or release.
2. The writer excludes `publishedTuning_`, the persistent
   `tuningSlotThisBlock_`, `retiredTuning_` and the two `snapshotClaims_`.
   It rechecks these protections before admitting a slot. If audio is
   inactive it can fold retirement to the current published slot. That step
   leaves the persistent latch intact.
3. Publication installs the prepared slot and serialized bytes, retires the
   former published index, then publishes the new index. The retirement
   predecessor and the persistent latch limit reuse before an active audio
   reader has latched what it observed. The active flag, indexes and claims
   participate in the established sequentially consistent bridge.
4. A prepared, nonempty rendering callback enters `tuningAudioActive_` before
   observing a slot. When controls are admitted it latches the observed
   index, tests the later publication once, keeps a valid choice, copies
   its data into `stableTuning_` and reinstalls Part's tuning pointers and
   routing modes. The callback exits the active scope at the end of
   rendering. Part retains a pointer to the stable object across blocks,
   never to a slot that a writer can recycle.
5. An off-audio reader claims an observed slot and rechecks the published
   index before reading its ordinary fields. It releases the claim after
   finishing. Bounded claim failure is part of the API.
6. The serialized byte vector `tuningBytes_` has its own control-side mutex.
   The relaxed `builtinTuningIndex_` reports label metadata. The immutable
   slot and its publication index determine the actual audio table.

A GCC Release layout probe gave 39,400 bytes for the copied table on Linux
x86-64. The source performs one copy and installation per valid admitted
callback. The rate of callbacks and rendering cost were outside the layout
probe. An equal index can denote different publications. Keep the copy and
the three-slot proof unless a separately measured, formally checked change
justifies modifying them.

## Restore transaction

```mermaid
flowchart TD
    Request[Host state / preset request] --> Admission[Writer admission]
    Admission --> Prepare[Decode, validate, stage and reserve tuning]
    Prepare -->|Failure before mutation| Reject[Return rejection]
    Prepare --> Preimage[Install committed preimage and enter bulk scope]
    Preimage --> APVTS[Replace APVTS and update sequence]
    APVTS --> Finish[Set quality and identity, publish tuning, request reset]
    Finish --> Complete[Leave bulk scope and report completion]
    Preimage -.-> Reentrant[Reentrant save sees preimage]
    Complete -.-> Audio[Next eligible callback adopts controls and reset]
```

| Responsibility | Owner and ordering |
| --- | --- |
| Admission | `StateWriterScope` serializes control writers under recursive `publicationLock_`, rejects nested writers and waits off audio for `stateUpdateGate_`. The callback uses a single acquire attempt and releases only if admitted. |
| Preparation and reservation | Validate schema, parameters, pitch modes, sequence and tuning before mutation. Sequence Lock controls preset preservation. A host session has separate flags and program identity handling. A reserved tuning slot is unpublished until the cohort is ready. |
| Preimage | `beginBulkPublication()` serializes the currently accepted state, stores the blob and metadata under `committedStateLock_`, advances `stateWriterGeneration_` and activates `bulkPublicationActive_` with release ordering. `BulkPublicationScope` clears the flag at exit. This replaces the before-CLEAN odd/even counter with the two values consumed by readers. |
| Adoption and completion | Restore replaces APVTS, stores the admitted sequence and synchronizes its ARP scalar, updates mode, quality and preset metadata, publishes tuning, records host-session authority and requests a reset if needed. Under the restore-completion build boundary, parameter or sequence notification failure after admissible mutation can finish the cohort and report incomplete notification. External listener side effects remain observable. |
| Reset and notification | `requestEngineReset_` persists until an eligible callback consumes it. `restoreRequestRevision_` identifies host calls. `restoreNotification_` packs revision and result together, rejects stale completions and requires a matching revision/result for acknowledgement. |
| Serialization and failure | During bulk publication, reentrant or concurrent saves and metadata queries read the committed preimage. A save outside that phase tries the publication lock and rechecks the flag on contention. File save completion needs its own exact writer generation to install user metadata. Validation/admission errors reject before mutation. The host API records the result even without a return value. |

The publication lock, preimage lock, audio admission gate and notification
token have different consumers. The callback acquires neither mutex. Keep
the preparation, preimage, mutation and notification boundaries when
simplifying local bookkeeping.

## Shruthi HD bridge and lifecycle

`Part` owns the patch, system settings and sequencer/MIDI state. The HD
voice uses a translated patch/system view during sound and control processing.
The view includes oscillators, mixer, filters, envelopes, matrix routes,
operators, board and pitch settings. The wrapper owns firmware-facing inputs
until they are imported. The HD voice owns its working pitch, gate,
envelopes, modulation and output samples.

| Boundary | Data and order |
| --- | --- |
| NoteOn | Import pending sources, volume and bass note. Seed HD RNG from the firmware RNG. Run HD NoteOn and trigger Part LFOs when the note fires, then export RNG and mirrored state. The former NoteOn patch refresh had no consumer at this boundary. The next render or an envelope-rate refresh reads a fresh view. `Part::TriggerLfos()` iterates its local LFOs. |
| NoteOff | Import pending modulation sources, release the HD voice, then export. This preserves edits such as STEP made between renders. |
| Control and audio blocks | Import sources, volume and bass note, transfer the RNG state, convert patch/system settings, run the matching HD entry, export RNG, sources, destinations, filter deltas and current volume. Only the audio path writes the HD output bytes to the firmware ring. |
| Initialization | Oscillator and envelope table descriptors are local to initialization because their setters copy the descriptors. The HD voice retains the instance-owned voice table descriptor by pointer. The Classic gate and pitch registers now compile only for the Classic variant. The mirrored 14-bit destinations are built only for Classic and debug-tap targets. Shipping HD still exports the firmware-facing destinations and filter deltas. |
| Independent test variants | Classic voice and oscillator are compiled by explicitly enrolled test targets. The generated board reference has a separate target-local arithmetic header. The [reachability inventory](../audits/CLEAN_REACHABILITY_INVENTORY.md) records these compile boundaries. |

`ParameterCache` exposes public controls and `PatchBridge` translates
them for Part. The engine owns the applied sequence, tuning installation,
quality and board transitions, converter drainage and MIDI scheduling.
Prepare, reset, release and wake have different timing and may hold different
pending work. Keep the current transition phases, state transfer order and
384-native-sample latency. Treat redundant storage independently from those
observable transitions.
