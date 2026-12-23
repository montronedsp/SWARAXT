# SWARA XT FM-1 · F12 performance guide

This guide covers the SWARA XT FM-1 1.0.0-rc.5 review candidate. It retains Stage scheduling and the compact 91429 bank. Installation and physical storage tests require separate owner approval.

## Startup sound

The short startup sound plays through the internal speaker when the jack switch confirms an empty audio socket. MASTER controls its level. The startup animation may hold its initial frame for up to 200 ms while the jack switch settles, and then runs for 1.900 seconds. A connected jack, uncertain detection, a note, transport activity or panel interaction cancels the startup sound. It is omitted from USB capture. Physical jack detection and display/audio timing remain to be verified on the instrument.

## Get playing

Flo Bass opens with your saved filter mode. The factory default is Classic. PLAY starts the melody without a held key. From HOME, turn ALGORITHM one click left for MIXER or one click right for OSC 1. The next clockwise click from OSC 1 opens OSC 2. On MIXER, press SEL to reach trim, tracking, sub shape and the source mask. SEL returns to MIXER.

**SELECT** is a rotary encoder. **SEL** is a separate push button. Turn ALGORITHM in either direction to step around the current page family, or tap the family button repeatedly to move forward. EDIT and LFO remember the page. Entering SEQ opens Randomize. Tap SEQ again for Steps, then Clock, Play Mode, Pitch and Routing. The Amber bar shows the section and page number. Page buttons glow dimly at idle and the selected section lights brighter. ARP and FX also light brightly when enabled. Entering ENV always starts at AMP ENV. Entering GLO starts at Performance. FX always opens the board.

MASTER controls output volume. OCT – and OCT + change keyboard octave from −2 to +2. Held keys retain their original release pitch. HOME cancels a dialog. It does not undo a sound edit. An asterisk marks changes in RAM. The 27 keys use monophonic note priority except during explicit step selection. USB notes from the keyboard use the chosen channel, or channel 1 in Omni.

## The four knobs

Read columns left to right as K1 through K4. A dash means no assignment. SELECT and SEL have separate columns. PLAY toggles transport throughout the instrument. REC and SAVE act on the current context as described below.

| Page | K1 | K2 | K3 | K4 | SELECT | SEL |
|---|---|---|---|---|---|---|
| HOME | Cutoff Hz | Resonance | Filter envelope depth | LFO 2 depth | Tempo | — |
| EDIT · MIXER | Operator | Balance | Sub level | Noise | Pre-filter trim | Detail |
| OSC 1 | Shape | Timbre | Semitones or FM ratio | Balance | Balance | — |
| OSC 2 | Shape | Timbre | Semitones or FM ratio | Fine detune | Balance | — |
| FILTER | Cutoff | Resonance | Filter envelope depth | LFO 2 depth | — | — |
| DETAIL | Trim dB | Key tracking | Sub shape | Source mask | — | Mixer |
| MATRIX | Route 1–12 | From | To | Signed amount | Route | — |
| ENV · AMP ENV | Attack | Decay | Sustain | Release | Speed 1×–8× | — |
| FILTER ENV | Attack | Decay | Sustain | Release | Speed 1×–8× | — |
| LFO 1 / 2 | Wave | Rate or beat | Attack | Mode | — | — |
| TIMING | LFO 1 sync | Division 1 | LFO 2 sync | Division 2 | — | Trace in diagnostic build |
| FX · Board | Program | X | Y | Off / On | Right to Clouds | HD / Legacy on regular delays |
| Clouds | Mix | Decay | Damp | Off / On | Left to Board | — |
| ARP | Direction | Octaves | Rhythm | Division | — | Toggle arpeggiator |
| SEQ · RANDOMIZE | Lane | Low | High | Undo / redo | Lane | Randomize |
| STEPS | Note, CV or degree | Rest / Note / Tie | Velocity | Value | Step | Toggle step selection |
| CLOCK | Tempo | Length | Division | Swing | — | — |
| PLAY MODE | Step / Arp / Seq | Gate | Rotation | Groove | — | Undo / redo |
| PITCH | Representation | Tuning | Step | Coarse pitch | Step | — |
| ROUTING | Auto / Int | — | USB sequence out | Free / Note / Jam | — | — |
| GLO · Performance | Dry / Classic | FX lock | Seq lock | — | — | — |
| MIDI | Receive channel | PC on/off | Default bank | USB sequence out | — | — |
| CLOCK | Auto / Int | Tempo | Click | — | — | — |
| SYSTEM | Confirm backup during recovery | — | — | Recovery only if blocked | Turn to TIMING | Panic and stop, or confirm initialization |
| BROWSE | Sound / Seq | Position | Sound group | Jump | Position | Load or confirm discard |
| SAVE · Sound | Type | Include sequence | Letter position | Character | Destination | Save or confirm overwrite |
| SAVE · Seq | Type | Destination | Letter position | Character | Destination | Save or confirm overwrite |
| SAVE · Setup | Type | — | — | — | — | Save settings |

### Sound design

Both oscillators retain 35 shape positions including Off, analog, CZ, linear FM, table and digital voices. K3 spans ±48 semitones, or the 25 original FM ratios. Selecting another shape preserves the old pitch until K3 moves. The User Wave position uses the ROM seed.

MIXER shows the full operator name. K1 steps through Sum, Hard Sync, Ring Mod, XOR, Fuzz, Crush 4, Crush 8, Fold, Bit Mask, Duo, Ping Pong 2, Ping Pong 4, Ping Pong 8 and Source Mask. The mask controls OSC 1, OSC 2, sub and noise with weights 2, 1, 4 and 8. The active sequence can supply the mask through VALUE. Trim spans −18 to 0 dB. Sub shape includes square, triangle or pulse one or two octaves down and Click, Glitch, Blow, Metal or Pop.

AMP is ENV 2. FILTER is ENV 1. The matrix abbreviates these as Amp and Filt. Destination suffix 1 still means the filter envelope and suffix 2 means amplitude.

**Set envelope speed with SELECT.** From HOME, press ENV once for AMP ENV or twice for FILTER ENV. Turn the SELECT encoder left for smaller steps or right for larger steps. The amber highlight moves along **SELECT SPEED**. No button press is needed. K1–K4 always edit attack, decay, sustain and release.

| Setting | Change per click | Clicks from 0 to 127 |
|---|---|---|
| 1× | 1 | 127 |
| 2× | 2 | 64 |
| 4× · startup | 4 | 32 |
| 8× | 8 | 16 |

Choose 8× for a sweep and 1× to reach any exact value. The selected step applies immediately in both directions, including during PLAY. Turning faster does not change it. Values stop at 0 and 127. Both envelopes share the speed. GLOBAL remembers it automatically. Changing speed leaves the envelope curves and the current sound untouched. Browsing and loading sounds keep the selected speed.

Choose a matrix slot, then source, destination and depth from −63 to +63. Unsupported CV routes imported at zero depth remain inactive. Turn K2 to choose a supported source. Slot 12 is scaled by the modulation wheel. LFO modes are Free, Key, Loop and Once. TIMING also contains real sound controls. Avoid turning K1–4 while reading diagnostics.

| Board program | K2 | K3 |
|---|---|---|
| Distortion | Fold | Fuzz |
| Crush | Rate | Bits |
| Comb + / − | Time | Feedback |
| Ring Mod | Frequency | Mix |
| Delay, Delay FB, Delay Dub and both Crush Delay variants | Time | Amount |
| Delay 1/16, 1/12, 1/8, 3/16 | Feedback | Amount |
| Looper | Time or replay pitch | Record / replay |
| Pitch | Pitch | Mix |

Press **FX** to open the board. Turn **K4 right** one click to enable it or **left** one click to bypass. Turn **SELECT right** to open Clouds and **left** to return to the board. K4 switches only the page you are on.

On Delay, Delay FB, Delay Dub, 1/16, 1/12, 1/8 and 3/16, tap the physical **SEL** button to switch between **HD** and **Legacy**. The help line shows the selection even while bypassed. With the board on, K4 reads **HD** or **LEG**. HD starts at boot and uses the clean 44.1 kHz delay from 91431. Legacy reproduces the more textured, variable-rate Fine delay from 91430. Both Crush Delay programs keep their own sound.

All seven delays share the current choice. SAVE records it with the sound, even when the board is bypassed. Browsing and bypass leave it alone. Switching during playback briefly fades the board and clears its repeats. Choose the mode before a passage if the existing tail matters.

Clouds follows the board output. It can also run with the board bypassed. The board and reverb have independent bypasses. A held loop is audio in RAM and cannot be saved as part of a sound.

### Timing and fault indicators

Tap **LFO** until the title reads **TIMING**. The standard build keeps one timing screen. Times are in microseconds, with percentages shown up to the 5,805 µs audio block deadline. A dash means no sample has been recorded. Restart to reset the peaks.

- **ISR max** is the longest measured audio interrupt.
- **End max** is the longest elapsed time from audio application entry through the Clouds worker's processing end.
- **Wet max** is the longest time spent in the Clouds worker.
- **OVERRUN** shows an audio deadline miss. **LOAD** shows the Classic load guard. **WET LAG**, **WET CPU** and **WET ISR** show why Clouds was limited.

On the diagnostic build, tap the physical **SEL** button on TIMING to cycle through the block timestamps, scheduling details, refusal counts and summary.

### Playing and recording

- Step mode supplies modulation while you play. Seq plays the melody. Arp uses held notes. Free runs the pattern as programmed. Note starts from a key and stops on release. Jam keeps running after release. C4 is the transpose reference.
- On STEPS, SEL changes the keyboard from notes to step selection. The sixteen white keys select steps. SEL exits. REC on STEPS enters notes one step at a time. REC on the sequence CLOCK page arms live entry. Press PLAY and play along. Leaving the page disarms recording. From elsewhere the first REC opens STEPS.
- Pitch modes are Legacy MIDI, Linear CV, Scale degree and Quantized CV. STEPS gives fine CV edits. PITCH gives coarse edits. Tie holds the gate into the next step. There is no separate per-step glide control in this FM-1 engine.
- K4 on ROUTING changes key behavior. The output switch here and in GLOBAL MIDI is the same switch. USB sequence notes are active in Seq with Legacy or Quantized pitch. In other modes the switch can be armed without transmitting sequence notes.
- Auto accepts external clock. Start and Continue restart from the top. Stop releases the transport. Clock pulses alone can set tempo. One port owns external transport at a time. Int ignores external realtime commands. A locked tempo cannot be edited.

## Finding and saving sounds

The Factory bank has 56 XT sounds, INIT, Amber Bass and Glass FM. In Extra, Ibiza Bass now leads straight to Sport Sub, Unwanted Truths and Vowel drone. The XT counter excludes the three onboard sounds. The 128 User sound slots and 64 User sequence slots are ready to use on blank storage. Existing SWARA sounds and sequences, including compatible older saves, appear automatically at their original numbers. You can browse and recall them without rewriting them.

Turn PRESETS to open BROWSE and move one position. No automatic audition occurs. Use K1 for Sound or Seq. From Flo Bass turn K3 left to jump directly to User. The six sound groups are Shruthi, Extra, MontroneDSP, INIT, FM-1 and User. Follow! stays the final read-only entry, immediately before U001. It retains its Shruthi credit, resonance 30 and filter envelope depth 12. K4 jumps ten positions in factory sounds, sixteen from User or eight in the sequence library. SELECT, K2 and PRESETS move individually. USED and EMPTY show occupancy. Press SEL to load. HOME cancels a discard prompt.

1. Press SAVE. It opens on Sound from sound pages, Seq from sequence or arp pages and Setup from GLOBAL. K1 changes the type. Opening SAVE leaves your performance running.
2. Turn **SELECT** to choose a slot, or turn PRESETS to find the next empty slot in either direction. On Seq, K2 also changes the slot. K3 chooses one of ten letter positions and K4 changes the character.
3. For Sound, set **K2 · SEQ** after choosing the destination. Turn right for Yes to embed a copy of the **current** pattern. Turn left for No to save just the sound. Yes is preselected for a linked destination or an edited pattern. Check the pattern before replacing a link. The separate sequence slot and its edit marker stay independent.
4. Press **SEL** once to save. For an occupied slot check its name, then press SEL again to confirm. **Replace + REMOVE seq?** means the old attachment will be removed. HOME backs out.
5. If you see **WAITING FOR IDLE**, stop playback and incoming MIDI, release notes and sustain, disengage the looper and let the effects fade. For **STOP USB AUDIO**, close the capture stream on the computer. Classic, board FX and Clouds can stay enabled. The request completes automatically when safe. HOME cancels a waiting request. Changing the destination, name or options also cancels it, so press SEL again after editing.
6. Keep power connected through **SAVING**. Wait for **Saved / verified** before switching off. For **SEL Retry read**, stop playing and press SEL to refresh the slot. Check the name again before saving. For **STORAGE PROTECTED**, choose another available slot or see [Blocked storage](#blocked-storage). If a save fails, check the destination before retrying.

**FX LOCK** controls recall. With the lock off, loading a new-format user sound restores board On/Off, program, both controls, HD or Legacy and Clouds On/Off, Mix, Decay and Damp. With the lock on, panel and MIDI recalls keep your current effects. Modulation routes still follow the incoming sound. SAVE always captures your current settings, including bypassed controls, with either lock position. A temporary pause for saving leaves those settings intact. Audio in the delay, looper and reverb buffers is never saved.

**Older sounds.** With the lock off, older records restore their board program, power and X/Y. They lack the new fields, so Clouds starts off and its knob positions and the delay mode stay at their current values. Factory sounds start with both effects off. Set the desired effects and explicitly save a user sound to retain them. Loading alone never upgrades a sound.

**SEQ LOCK** preserves the current pattern and playback configuration on sound recall. With the lock off, a stored companion can replace the pattern when stopped and released. Sequenced Motion is the only factory companion. An unlinked sound always leaves the sequence alone. During playback, an active external clock, sustain or held notes, recall changes the sound only and never queues a later surprise replacement. Manual sequence selection is independent of the lock and requires stopping and releasing first.

## GLOBAL autosave

GLOBAL remembers the MIDI receive channel, Program Change switch, default bank, FX LOCK, SEQ LOCK, Dry or Classic, Auto or Internal clock, internal BPM, click, keyboard octave, ADSR encoder speed and USB sequence output. With no saved settings, Classic and SEQ LOCK start on, FX LOCK, PC and sequence output start off and the bank is User. A companion sequence can change the current BPM. Only an explicit tempo edit changes the startup BPM. Bank Select messages, external clock ownership, playback, notes and warnings stay temporary.

- **G** means a preference change is waiting to save. The star shows separate sound or pattern edits. Stop playback, external MIDI traffic and USB capture, release keys and pedal, disengage the looper and allow the effects to fade. Leave the panel idle for at least two seconds. With effects, allow about 2.6 seconds of silence. Automatic saves are spaced at least ten seconds apart. Wait for **G** to disappear before power-off.
- To save settings yourself, open GLO, press SAVE, check that Setup is selected and press SEL. This also handles **Log full / SAVE Setup** during a long session. Do this at a break in the performance.
- **!** means settings need attention. Check GLO. For **Initialize in SYSTEM**, first verify your backup. For **Spare protected** or a persistent read error, keep your backup and stop writing. A restart loses unsaved edits. Check which values were recalled before editing again.

## Blocked storage

If SAVE shows **SYSTEM: Init Library**, incompatible data blocks the selected destination. Other available slots still work. If GLO shows **Initialize in SYSTEM**, the conflict affects GLOBAL settings. SYSTEM offers K4 only when it detects a conflict. For **SEL Retry read**, retry in SAVE and check the slot name before proceeding. A failed read alone never calls for initialization.

**Recovery can erase incompatible data.** First make and verify a complete 1 MiB [backup of this FM-1](FLASHING.md). Keep a second private copy.

1. Stop playback, external MIDI traffic and USB audio capture. Release notes and sustain, disengage the looper and let echoes fade.
2. From HOME press GLO and turn ALGORITHM one click left to SYSTEM. Turn K4 right. Check whether the screen says **Initialize User Library**, **Initialize GLOBAL** or **Library + GLOBAL**. Recovery covers all detected conflicts shown, including blocked slots beyond the one you selected.
3. Turn K1 right to select **I have a backup: YES**. The instrument cannot check your backup. Press SEL to confirm or HOME to cancel.
4. Keep power connected until **Repair complete**. The instrument waits for quiet and keeps valid SWARA records. HOME stops after the current operation. If interrupted, completed changes remain in place. Resume only if SYSTEM still offers recovery. If a separate slot still needs a read retry, SYSTEM shows the SAVE retry hint instead of **Repair complete**. For a persistent read error or **Spare protected**, stop and keep your backup.

## MIDI and recovery

See [the MIDI program table](F12-MIDI.md). The USB and TRS inputs share the receive channel setting. Other supported messages include notes, pitch bend, channel pressure, modulation wheel, volume, sustain, CC2, CC4, CC16, CC17, All Sound Off and All Notes Off.

For a wet warning, open FX, turn SELECT right and turn K4 off. For a load trip, stop transport and release notes and sustain. Open GLO from HOME and turn K1 left to Dry. If already Dry, bypass the board with FX K4. For panic, enter GLO from HOME, turn ALGORITHM one click left to SYSTEM and press SEL. Recovery and Download Mode remain unchanged. Preserve your original backup and known working firmware.
