# OPT-EXACT performance investigation

The direct comparison source is merged CLEAN revision `26f930d456b34cbef4621646fa2653872b34c0c0`. Its complete tree `fafccab0837860d3d5f49b26c83f5cfc7bffabe2` also identifies the artifacts produced from CLEAN candidate `e29d3ba5488fbf2303f3a22ead103737c9ce9d45`. The initial experiments below precede baseline admission. The final research and integrated 1.4.0 measurements appear in the last section.

Both CLEAN extended comparisons passed. The post-merge Sonar analysis of this revision failed its Quality Gate on new-code coverage at 69.5%. Reliability, security and maintainability were A, duplication was 1.0%, and security hotspot review was 100%. [Direct differential](https://github.com/montronedsp/SWARAXT/actions/runs/46303449956) · [Historical differential](https://github.com/montronedsp/SWARAXT/actions/runs/46303491858) · [Windows](https://github.com/montronedsp/SWARAXT/actions/runs/46303488576) · [Linux](https://github.com/montronedsp/SWARAXT/actions/runs/46303486152) · [Sonar](https://github.com/montronedsp/SWARAXT/actions/runs/46305229860)

## Cost on the shipping path

| Boundary | Work and frequency |
| --- | --- |
| Prepare | Allocates FIR history, designs or selects kernel banks and initializes the selected circuit and transport. Rate changes and bank transitions have different costs from held-note rendering. |
| Admitted callback | Captures controls and sequence, selects tuning, copies 39,400 bytes to the audio-owned table and installs its consumers. `PatchBridge` loads atomics and translates parameters to firmware. At 48 kHz / 32 this is 1,500 admissions and 59.1 MB of logical copied payload per second per instance. Physical DRAM traffic depends on cache residency. |
| Host sample | Dispatches due MIDI and transport events and checks for wake. Sounding output uses 256 coefficient interpolations, 256 products and an ordered float sum. Output protection and the final gains depend on the active board and drain state. In dormancy the native phase and control clock still advance. |
| Native transaction | Each burst supplies 40 samples at 20 MHz / 510, about 980 bursts/s while continuously sounding. The two oscillators, modulation, envelopes, LFOs, mixer and firmware ring feed the selected filter and board. A 64-frame block at 48 kHz consumes 52.29 native samples on average. The actual callback can cross a different number of burst boundaries. |
| Classic native sample | At 4×, phase zero reads one delayed input. Three other phases traverse 256 taps each. Decimation traverses 1,025 taps. The converter invokes the nonlinear board four times in the original order. At 2× the corresponding counts are 256 and 513. At 1× the converter bypasses both convolutions. |
| Board tick | CV reconstruction advances on every tick. A changing cutoff recomputes the frequency and four pole gains. For each feedback iteration the board previews four poles, then commits four more after the loop. With 4× and a four-iteration budget this permits up to 80 pole evaluations per native sample. High quality permits 144. The convergence predicate can stop earlier. |
| Dual and effects | Dual uses the SVF board and its compensating native delay. The selected effects path processes DAC codes and stateful feedback before the host SRC. Looper and terminal-bias transitions preserve ownership of their delay history. |
| Latency | The 256 native samples of filter delay and 128 native samples of host FIR delay account for the 384-sample contract. The host reports 471 frames at 48 kHz. No experiment changes either filter length. |

### Source and machine

Shruthi was pinned at `56bfe78a27cd7430ab4531439d4efc2834353b17`, avrlib at `af7266e5b48ae20c0f83d4352c75c1068545cffc` and JUCE at `3fb5cbc0340758596dac39f7c8de47d562b4896e`. The measurement host was an Intel Core i5-8265U, x86-64, four cores with SMT and 6 MiB shared L3. The Linux governor was powersave. Pinning selected logical CPU 2, with sibling 6 available to the system. The workstation initially used battery and then AC. Warm-up and alternating order limit drift, but scheduling, turbo and temperature remain uncontrolled. No power or scheduling policy was changed.

The downloaded Clang Release artifact from the Linux qualification run passed its package checksum. The loaded module had SHA-256 `30f439ba43656e9084abdb5846a6e6377b477bc32a5356e9624fac36ba874a21`. Linux user-mode cycle sampling of that loaded VST3 at 48 kHz / 64, one held note, attributed 27.40% to the selected-filter function, 26.88% to the IR3109 board, 4.76% to pole evaluation and 10.03% to the libm symbol shared by double `tanh` and `tanhf32x`. These are exclusive instruction-pointer samples from one workload. Several of the hottest instructions inside the selected-filter function were the interpolation and decimation loops. At 48 kHz / 32 in settled idle, 37.15% landed on libc's `rep movsb` instruction, 11.39% in the wake check and 9.24% in rounding. A shared copy instruction alone cannot distinguish all callers. The independent tuning-only plugin experiment below measures its contribution.

## Numerical experiments

The scalar experiments loaded the original shipping headers and one alternative at a time. GCC 15.1.1 and Clang 20.1.8 used C++17, `-O3 -DNDEBUG` and their default x86-64 instruction baseline. All FIR runs retain one sequential sum per output phase. No native-only flags, reciprocal substitution or fast math were used. Kernel timing excluded the first 4,096 samples and consumed every output after timing.

| Experiment | GCC baseline → alternative, ns/sample | Clang baseline → alternative, ns/sample | Decision |
| --- | ---: | ---: | --- |
| Cache both OTA attenuation and TPT denominator, board tick | 1,475 → 1,487 | 1,540 → 1,527 | Mixed sub-1% changes. Leave the pole representation alone. |
| Compute one matched cutoff/gain for the four production poles, modulated board tick | 1,445 → 1,413 | 1,509 → 1,494 | Current traits agree on frequency scale and sample rate. The board-level improvement is small and constrains future stage traits. |
| Split host FIR into two spans, 48 kHz | 311 → 301 | 319 → 318 | Small and compiler-dependent. |
| Branch for contiguous host history, fall back on wrap | 311 → 298 | 319 → 315 | Limited end-to-end ceiling on the measured Classic workload. |
| Mirror only the first 255 host history entries | 311 → 296 | 319 → 320 | Extra storage and store maintenance lack a cross-compiler benefit. |
| Store Classic interpolation coefficients in phase order | 1,978 → 1,945 | 1,952 → 1,947 | Added immutable coefficient storage has little return. |
| Specialize only the coefficient stride | 1,978 → 1,953 | 1,952 → 1,931 | Minor gain. |
| Compute the three independent fractional 4× phases together | 1,978 → 1,454 | 1,952 → 1,422 | 26.5% / 27.1% lower pure converter time. The complete modulated Classic filter fell from 7,765 to 7,285 ns/native sample with GCC and from 8,001 to 7,405 with Clang. |

For 4× interpolation the coefficient that baseline phase `p` consumes at step `j` is exactly `h[4*j+p]`. All three phases multiply the same history sample by separate coefficients. Traversing their three ascending tap sequences together preserves each addition and each operand. The shipping nonlinear callback changes the circuit and cannot mutate the converter's input history or its immutable kernel. Its four invocations and the decimation remain sequential. The experiment keeps the existing phase-zero operation, output history cursor and reset behavior. The independent phases give the compiler parallel lanes without a horizontal floating-point reduction. The other factors retain the original traversal.

## Tuning publication

The stable table equals the last continuously protected audio slot after successful initialization or copy. The writer excludes the published, retired, persistently latched and claimed slots, with a recheck before reservation. The isolated optimization reads the previous audio latch before changing it. It copies on any initial change of slot, any invalid-slot fallback or any second-stage reselection. It skips the copy only when the same valid slot remained protected throughout. Index equality after a temporary change would be insufficient. The audio thread still executes both publication observations, the existing SC latch stores and every consumer installation. The writer protocol, the selected publication and the callback where a newly published table becomes audible are unchanged. Rejected control admission does not enter the latch function.

With GenMC v0.20.0 / LLVM 20.1.8, the extended RC11 model asserts that the stable payload and validity equal the selected slot at the original copy point. Two callbacks and two publications explored 2,033 complete executions. A separate one-publication configuration with a concurrent claim reader explored 285. Both passed. A control disabling the required copy failed the new equality assertion. The native tuning ownership fixture passed with zero failures, including controlled writer/reader schedules, claim exhaustion, factory/state handling and idle import. These finite checks supplement the continuous-protection argument.

### Loaded GCC VST3, tuning change alone

Medians below are medians of six per-run percentiles with alternating A/B and B/A order. The native binaries used matched GCC Release `-O3 -flto`, baseline SHA-256 `820fefd001f564d27e4bff9e454b505bcd5cbc374712dcdc78561ba6bafebda6` and tuning experiment `139cfff788c08833c31d3f684d0cd217bb6a3eecb0e35f0b5e36da348c681ecc`. Each instance warmed for one third of a second. Idle runs measured 2,400 callbacks each and held-note runs measured 640. Multi-instance times cover the sequential work of all instances against one buffer deadline.

| Rate / block | Instances, stimulus | Median µs, baseline → tuning | P99 µs, baseline → tuning | Deadline misses, baseline → tuning |
| --- | --- | ---: | ---: | ---: |
| 44.1 kHz / 16 | 1 idle | 1.87 → 0.96 | 4.83 → 2.65 | 0 → 0 |
| 48 kHz / 32 | 1 idle | 2.37 → 1.29 | 5.45 → 2.35 | 0 → 0 |
| 48 kHz / 256 | 1 idle | 5.96 → 4.89 | 23.11 → 17.48 | 0 → 0 |
| 48 kHz / 64 | 1 held | 305.66 → 306.68 | 698.36 → 707.08 | 0 → 2 |
| 96 kHz / 128 | 1 held | 337.85 → 332.12 | 721.03 → 695.66 | 0 → 3 |
| 192 kHz / 256 | 1 held | 376.14 → 370.71 | 765.01 → 777.50 | 2 → 2 |
| 48 kHz / 64 | 4 idle | 12.07 → 7.01 | 35.26 → 24.96 | 0 → 1 |
| 48 kHz / 129 | 2 held | 1,608.04 → 1,634.14 | 2,240.94 → 2,247.17 | 6 → 73 |

The 32-frame idle callback fell about 46%. Held-note tail behavior needs a separate control. In the two-instance experiment, 67 of 73 candidate misses occurred in one repetition. Its median was 1,776 µs and its p99 was 4,259 µs. All observed misses count. These runs do not establish a worst-case execution bound.

## Combined loaded-plugin comparison

The combined experimental module adds only the three parallel 4× FIR phases to the tuning alternative. Its GCC VST3 hash is `646401025c03ee153b42baccdc904b760b788d2ca8d70da4be696ff8a8f984d9`. Each workload ran the baseline, tuning alone and the combined module six times, rotating and reversing their order. All 186 runs used AC power. Observed package temperatures before or after runs ranged from 53 to 82 °C. The median empty wall bracket was 16 ns and the median thread CPU bracket was 532 ns. Thread CPU below is gross, including that bracket, per rendered frame per instance. Timing excludes the host's output checks. The two-instance row includes six additional, interleaved runs of the identical baseline module as a control.

| Rate / frames | Instances, stimulus | Median µs | P95 µs | P99 µs | Thread ns/frame | Deadline misses |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 44.1 kHz / 16 | 1 idle | 1.78 → 0.95 | 2.48 → 1.38 | 6.43 → 3.23 | 160.8 → 105.7 | 0 → 0 |
| 48 kHz / 32 | 1 idle | 2.16 → 1.30 | 3.83 → 2.59 | 7.27 → 3.97 | 95.6 → 63.9 | 0 → 0 |
| 48 kHz / 256 | 1 idle | 6.22 → 5.17 | 12.62 → 9.59 | 22.13 → 21.07 | 31.9 → 25.9 | 0 → 0 |
| 48 kHz / 64 | 4 idle | 12.51 → 7.09 | 25.52 → 14.03 | 38.40 → 28.00 | 57.5 → 34.5 | 0 → 0 |
| 44.1 kHz / 32 | 1 held | 260.79 → 239.25 | 333.87 → 308.95 | 384.98 → 364.47 | 6,364.3 → 5,869.0 | 4 → 3 |
| 48 kHz / 64 | 1 held | 318.87 → 285.83 | 620.68 → 566.82 | 723.49 → 665.55 | 6,011.7 → 5,428.7 | 4 → 1 |
| 96 kHz / 128 | 1 held | 332.38 → 305.42 | 638.26 → 588.27 | 735.00 → 677.07 | 3,135.4 → 2,867.3 | 3 → 4 |
| 192 kHz / 256 | 1 held | 373.63 → 340.33 | 670.61 → 613.12 | 774.54 → 721.98 | 1,716.8 → 1,570.1 | 4 → 3 |
| 48 kHz / 129 | 2 held | 1,651.14 → 1,496.84 | 2,055.72 → 1,885.44 | 2,289.07 → 2,080.15 | 6,039.7 → 5,479.3 | 14 → 9 |
| 48 kHz / 127 | 1 wake/release | 800.53 → 744.88 | 1,005.30 → 930.49 | 1,118.56 → 1,055.69 | 5,901.7 → 5,509.5 | 4 → 4 |

At 48 kHz / 64 the combined held-note median fell 10.4%, from 23.9% to 21.4% of the callback deadline. The separately measured tuning-only median was 311.77 µs, versus 285.83 µs after adding the FIR change. At 48 kHz / 129, two held instances produced 14 baseline, 11 identical-binary control, 10 tuning-only and nine combined misses. The earlier burst of 67 misses did not recur. The absolute maxima remain sensitive to workstation scheduling.

### Independent bit comparisons

* GCC and Clang each compared 1,507,351 nonlinear callback **inputs**, their order, a stateful nonlinear callback's state, and 393,222 decimated outputs bit-for-bit. The stream included multiple factor switches, history wraps, resets, negative zero, subnormals and bounded full-scale samples.
* The unchanged solver was also built with four experimental coefficient and cache alternatives. Each compiler compared 65,792,000 bytes per alternative, covering 256,000 ticks, 23 captured state values, feedback decisions, iteration count, residuals, final commit and output. All matched the independently built baseline on the same compiler.
* Six host rates from 8–384 kHz passed direct output comparison for all three host FIR alternatives through resets, full-ring overflow, silence, wrap and nonfinite input sanitation. The Classic coefficient-layout, stride specialization and three-phase alternatives matched across factors 1, 2, 4 and 8.
* The loaded baseline, tuning and combined GCC modules produced byte-identical complete stereo captures and component state for idle, held and boundary-offset note on/off at blocks 16, 64, 127 and 257 across four rates. Each comparison covered 6,681,600 audio bytes and four 7,195-byte serialized states. The host checks the expected silent or sounding peak and rejects nonfinite samples. The processor's reported latency agreed at each rate.

Six more states were restored **through the VST3 interface** and round-tripped through serialization. The state comparison checked each requested parameter and filter quality. Each workload issued note on and off at the last sample of selected blocks, at 48 kHz / 128. Four alternating repetitions per module each captured 900 stereo callbacks. All audio and state comparisons passed. File I/O occurs after each callback and can influence the scheduling of the next callback.

| Restored scene | Median µs, baseline → combined | P99 µs | Observed misses |
| --- | ---: | ---: | ---: |
| high-resonance | 1,368.4 → 1,309.1 | 1,835.1 → 1,759.8 | 4 → 6 |
| eco | 405.5 → 404.9 | 626.4 → 576.5 | 0 → 1 |
| distortion | 808.4 → 744.1 | 1,129.6 → 992.1 | 1 → 1 |
| feedback-delay | 805.6 → 747.8 | 1,162.9 → 1,062.1 | 1 → 1 |
| looper | 823.6 → 742.4 | 1,137.3 → 1,095.1 | 3 → 3 |
| long-release | 800.7 → 737.4 | 1,116.6 → 1,054.5 | 1 → 4 |

High resonance spends a larger share of its time in the solver. Eco uses 2× and shows essentially the original active median. The unchanged effects and solver account for the remaining work. Misses increased in some scenes, including high resonance and long release. The figures do not establish elimination of deadline overruns.

## Instrumented qualification and remaining candidates

The source-bound Clang Release `LastTest.log` provides separate subsystem timing. With a held note at 48 kHz / 256, the instrumentation counted 10,457 native bursts and 418,280 filtered samples over 2,000 callbacks. It attributed 96.17% to the filter region, including its downstream native work, 0.24% to the native voice and 3.50% to the residual SRC/output region. Fresh idle and post-release each skipped all 512,000 host samples, rendered zero native bursts and advanced 10,457 and 10,458 control blocks respectively. This attribution uses a different runner and instrumented binary. It is not a matched speed comparison with the local modules. The hosted Clang Release manifest enumerates eight Classic, 22 effects, 30 SRC and six Dual native reference cases for CLEAN. [Source qualification run](https://github.com/montronedsp/SWARAXT/actions/runs/46303486152)

| Candidate | Evidence and disposition |
| --- | --- |
| HD oscillator, modulation, mixer and native ring | The entire timed voice region was 0.24% in the held-note fixture. Even making that region free would save at most 0.24% in that workload. Preserve sync-byte advancement, firmware RNG order and the handoff through the 40-sample ring. A different oscillator or patch may have a different profile. |
| Patch translation and rounding | Rounding was visible in settled idle. A blanket dirty flag would also need to track MIDI CC, NRPN, restore, wake, sequencer and firmware changes. Direct tests write the raw cache. Retain the translations until an exact bounded alternative beats the simpler measured tuning intervention. |
| Stable tuning consumer installation | Null degree/unit arguments cause the sequencer setters to retain their arrays. They still update mode and pointers. Preserving those calls avoids coupling the copy decision to pitch-mode and sequence adoption. |
| Digital board | Feedback, recording, playback, DAC fixed-point state and terminal retirement have sample dependencies. There was no isolated, measured board bottleneck that justified changing its arithmetic or copying history. |
| Solver and host SRC | The cache and history variants produced small or compiler-specific gains. The serial solver depends on the previous estimate and four ordered poles. Keep division, convergence, final commit, finite handling and libm calls intact. |

The third isolated variant attempted to skip an already settled wake predicate only until the next MIDI dispatch, transport check, native-control update or callback boundary. On top of the measured pair, its 48 kHz / 256 idle median fell from 5.71 to 3.42 µs. Four idle instances at 64 frames fell from 7.58 to 4.99 µs, with one candidate miss versus zero. For a held note at 64 frames, the median increased from 293.48 to 300.08 µs and p99 from 654.00 to 719.28 µs. The candidate adds state to the host loop, on every sample. Keep it experimental pending a design that preserves the idle benefit and avoids active-path tail cost.


### Direct processor, machine counters and timing controls

A second harness called the uninstrumented shipping GCC processor directly. It linked the same optimized production objects and exercised the manual Dual selector, which is outside serialized preset state. Each of six alternating repeats compared the complete stereo output and committed state. At 48 kHz / 129 frames, each scene generated 1,651,200 audio bytes over 1,600 callbacks. The mixed timeline changed both filter banks, restored serialized state twice, published successive built-in tunings, changed sequence pitch modes, sent dense CCs, automated cutoff and issued CC120 during note/release transitions. The held Dual runs varied substantially. Timing here does not establish a separate gain in the SVF equations.

| Scene | Median µs, baseline → combined | P99 µs | Deadline misses | Serialized bytes per run |
| --- | ---: | ---: | ---: | ---: |
| dual | 63.48 → 51.94 | 113.50 → 113.66 | 0 → 0 | 7,135 |
| dual-idle | 4.85 → 3.25 | 7.96 → 6.39 | 0 → 0 | 7,135 |
| transitions | 53.33 → 51.70 | 1,032.51 → 957.39 | 2 → 0 | 7,071 |

Linux user-mode hardware counters include module loading, prepare, warm-up, processing, host checks and shutdown. The counts are medians of four paired runs per event group. The held workload used 2,600 measured callbacks at 48 kHz / 64. Idle used 85,000 at 48 kHz / 32. The counters support the direction of the measured timing differences. Cache events and branch misses varied between runs.

| Counter | Held, baseline → combined | Idle, baseline → combined |
| --- | ---: | ---: |
| instructions | 4,364,192,274 → 4,024,057,762 | 1,054,977,844 → 1,051,487,036 |
| cycles | 3,950,241,872 → 3,618,678,774 | 832,394,270 → 552,895,307 |
| branches | 608,231,693 → 513,844,546 | 264,340,719 → 263,398,598 |
| branch-misses | 3,371,944 → 4,333,096 | 844,125 → 1,103,571 |
| cache-references | 28,825,514 → 23,426,515 | 23,178,860 → 1,290,079 |
| cache-misses | 2,379,683 → 3,187,879 | 414,904 → 289,672 |

In the held run, both branch misses and cache misses increased even as total cycles fell. At 48 kHz / 64 the combined module won all six paired median timings, with reductions from 4.4% to 16.6%. At 48 kHz / 32 idle the paired reduction was 36.5–42.9%. The observed held maxima in the six-run matrix were 2,563 µs for baseline and 2,226 µs for combined. At the 127-frame wake/release boundary the observed maxima went the other way, 2,769 → 2,835 µs. The maximum does not identify a hard realtime bound.

The generic x86-64 kernel disassemblies show packed double multiplication and addition across separate phases, with no FMA instruction in either baseline or phase-interleaved binary. Shipping ELF data and BSS sections were identical in size. The combined text segment grew by 1,344 bytes, and the FIR uses three local doubles. Tuning adds no per-instance payload or atomic field.

An identical-module control compared the wall timer alone, wall time with thread CPU brackets, and those brackets with user-cycle sampling at 499 Hz. The values are medians of six runs. This measures host observer effects. The separate hosted subsystem timers also enclose individual stages and cannot be calibrated by comparing different hosted and local machines.

| Timer mode | 48 kHz / 32 idle median µs | 48 kHz / 64 held median µs |
| --- | ---: | ---: |
| wall | 2.10 | 307.64 |
| wall+cpu | 2.13 | 308.51 |
| sampled | 2.13 | 310.60 |

An independent serial interpolation test using an ascending, modulo-indexed reference ring also passed with GCC and Clang. Deliberately substituting phase one's coefficient for phase two's caused both controls to fail at the nonlinear input. The proposed production and regression diff is staged as a BUILD research artifact pending native baseline admission.

## Reproducing a loaded-plugin measurement

The Linux SDK host accepts an unpacked Release module, sample rate, block size, stimulus, callback count, instance count and an optional capture filename. Each run constructs fresh instances. Stimulus 0 is idle, 1 holds MIDI note 60, and 2 schedules repeated note on/off on the last frame of a block. Set `SWARAXT_BENCH_INITIAL_STATE` to a serialized VST3 component state to replay a preset or quality selection. When capturing, the host writes both channels in callback/instance/channel order and the first instance's serialized component state to the sibling `.state` file. Module loading and configuration occur before the timed interval.

These commands assume the source checkout shown below, a verified BUILD mount and a path to a previously built Linux module. Use the same host binary for both comparisons.

```bash
mountpoint -q /run/media/deck/BUILD && test -w /run/media/deck/BUILD || exit 1
work=/run/media/deck/BUILD/SWARAXT-OPT-builds/replay
mkdir -p "$work"/{tmp,cache,config,data}
export TMPDIR="$work/tmp" XDG_CACHE_HOME="$work/cache" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data"
sdk=/run/media/deck/BUILD/SWARAXT/dependencies/JUCE/modules/juce_audio_processors_headless/format_types/VST3_SDK
g++ -std=c++17 -O2 -I"$sdk" /run/media/deck/BUILD/SWARAXT-OPT/Tools/Performance/Vst3CallbackBench.cpp -ldl -o "$work/vstbench"
taskset -c 2 "$work/vstbench" "$BASELINE_MODULE" 48000 64 1 1600 1 "$work/base.f32"
taskset -c 2 "$work/vstbench" "$CANDIDATE_MODULE" 48000 64 1 1600 1 "$work/candidate.f32"
cmp "$work/base.f32" "$work/candidate.f32" && cmp "$work/base.f32.state" "$work/candidate.f32.state"
```

CSV columns are sample rate, frames, stimulus, measured callbacks, instances, reported latency frames, median, p95, p99, p99.9 and maximum µs, observed misses, peak, render digest, gross thread CPU ns/frame/instance, median wall timer ns and median CPU timer bracket ns. Use 10,000 or more observations to interpret p99.9. The raw ordered-run records and binary hashes remain on BUILD in `SWARAXT-OPT-builds/evidence`. To reproduce the isolated kernel trials on this checkout, run `python3 build.py`, `python3 compare.py` and `python3 firbench.py` from the saved `experiments` directory with its existing variant headers and BUILD temporary environment. Production LTO module timings and non-LTO kernel timings answer different questions.

## Initial admission checkpoint

The Windows Release, Debug and ASan jobs and Linux GCC Debug, ASan/UBSan, TSan, RTSan and fuzz were still outstanding at the measurement checkpoint. Linux GCC Release and Clang Debug and Release passed.

The two candidates for production review are the continuously protected tuning copy and ordered independent 4× FIR phases. The draft currently contains the measurement host and investigation. No OPT shipping revision or immutable comparison selector has been admitted. Native Windows, remaining Linux configurations, direct OPT and historical comparisons, sanitizers and final source-bound fuzz, validator, CodeQL and REUSE results belong to the eventual candidate. Listening and real-DAW acceptance remain separate. This repository builds Windows and Linux. The established SRC, solver, oscillator, numerical policies and 384-native-sample latency continue to define the qualification contract.

### Identical-binary deadline controls

The high-resonance and long-release scenes each ran ten interleaved repetitions at 48 kHz, block size 128 and 1,200 measured callbacks per process. A1 and A2 loaded the same CLEAN module. B1 and B2 loaded the same experimental tuning-plus-FIR module. Both capture-enabled and capture-disabled runs used the same MIDI sequence and thread affinity. All runs matched the scene's output digest. Every captured stereo stream and serialized component state also matched byte for byte. The deadline was 2,666.67 µs.

| Scene and binary | Callbacks | Wall misses | Thread CPU reached the deadline on a missed callback | Median per-run P50 / P99 / P99.9, µs | Worst wall time, µs |
|---|---:|---:|---:|---:|---:|
| High resonance, CLEAN | 48,000 | 113 | 84 | 1,381 / 1,835 / 1,969 | 12,496 |
| High resonance, combined experiment | 48,000 | 68 | 63 | 1,320 / 1,770 / 1,905 | 15,329 |
| Long release, CLEAN | 48,000 | 32 | 24 | 817 / 1,135 / 1,247 | 12,403 |
| Long release, combined experiment | 48,000 | 27 | 27 | 746 / 1,042 / 1,189 | 3,159 |

The two baseline labels alone produced 15 versus 45 high-resonance misses with audio capture disabled. The experimental labels produced 21 versus 15. A wall miss with sub-deadline CPU time shows that elapsed time outside the thread contributed to crossing. In the other 198 of 240 misses the thread CPU observation itself reached the deadline. That clock brackets the slightly narrower wall timer. Only three misses coincided with a note-on or note-off callback. These observations support lower typical callback costs and show substantial run-to-run variation in misses. The maximum high-resonance callback was longer in the experiment. A zero-miss or improved worst-case guarantee would be unsupported.

Set `SWARAXT_BENCH_CALLBACK_TRACE` to a file path when invoking the callback host. It writes callback index, elapsed nanoseconds and thread CPU nanoseconds in original callback order after measurement. Use separate processes for repeated loads, record each module SHA-256 before the run and compare the complete audio and state files from the capture-enabled controls.

### Eight-phase interpolation

Shipping Classic selects 4× at its internal rate. High quality raises the solver budget from four to eight iterations. The 8× converter is used by the explicit factor overrides in the solver, IR3109 and sonic-quality tests. An isolated seven-accumulator implementation preserved all 1,507,351 nonlinear inputs, 393,222 outputs and callback states bitwise on each of GCC and Clang, across factor changes and resets. In twelve alternating 180,000-sample trials per compiler, the median 8× FIR cost fell from 7,313 to 5,162 ns/sample on GCC and from 6,921 to 5,104 ns/sample on Clang. These are converter-only timings from a shared workstation. The absence of a shipping 8× path leaves no instrument-level benefit to justify that specialization.


## Final bounded numerical research

The CLEAN qualification candidate `e29d3ba5488fbf2303f3a22ead103737c9ce9d45` and merged CLEAN `26f930d456b34cbef4621646fa2653872b34c0c0` share tree `fafccab0837860d3d5f49b26c83f5cfc7bffabe2`. All three MSVC and eight Linux native profiles and both aggregate gates passed. The two standalone differentials each matched 57 factory and 68 effects captures, including serialized state. Main through the atomic-coverage repair has the same production Source tree. [Windows](https://github.com/montronedsp/SWARAXT/actions/runs/46303488576) · [Linux](https://github.com/montronedsp/SWARAXT/actions/runs/46303486152) · [Direct differential](https://github.com/montronedsp/SWARAXT/actions/runs/46303449956) · [Historical differential](https://github.com/montronedsp/SWARAXT/actions/runs/46303491858)

### Ordered sparse decimation

The materialized 2×, 4× and 8× banks have 513, 1,025 and 2,049 taps respectively. Each contains 256 positive zeros, all at integer phase and outside the centre. Every centre is positive. The smallest nonzero coefficient magnitude in the two shipping banks exceeds 2⁻²³. These checks read the actual normalized binary64 banks. Eco selects 2×. Normal and High select 4× with four and eight solver iterations respectively.

On the board path, the nonlinear stage clamps its output to a finite float before promotion into double history. Even the smallest nonzero product of a binary32 subnormal and a nonzero shipping coefficient is a normal binary64 number. All products and their sums remain far from binary64 overflow and underflow, including exact cancellation residuals. Removing a zero product therefore cannot alter a nonzero sum. Starting from positive zero, ordinary nearest rounding, upward rounding and rounding toward zero keep the same zero sign through exact cancellation and zero additions. Downward rounding can select negative zero from an omitted product. When the sparse double result is zero in that mode, the converter replays the dense calculation. The generic callback, latency identity fixture and research factors keep their dense decimator, including multiplication by zero for nonfinite callback outputs.

The portable specialization visits groups of one or three nonzero products in the original order on each side of the centre. It adds the centre once and calls the nonlinear stage in its original order. It uses the existing kernel and history storage. Alternatives included indexing past zeros with a predicate, grouping at runtime, preparing products independently, and explicit SSE2 and AVX2. No horizontal reduction or new processor dispatch is needed in production.

| Complete converter, ns per input | Ordered interpolation | Ordered interpolation and sparse decimation |
| --- | ---: | ---: |
| g++, 2× | 856 | 556 |
| g++, 4× | 1454 | 1114 |
| clang++, 2× | 830 | 562 |
| clang++, 4× | 1417 | 1157 |

The independent serial oracle checked each callback input, callback result, recurrence state, both doubled histories, both cursors and the returned float. Each compiler/configuration compared 302,400 finite callback cases across four rounding modes, gradual underflow and FTZ/DAZ, reset, reprepare, factors 1/2/4/8, signed zeros, subnormals, cancellation and bounded excitation. Deliberately reading the coefficient after the centre failed on both compilers. Separate independently built drivers compared the complete generic byte stream with original CLEAN, including infinity and signed NaNs, under GCC and Clang with contraction off and fast. A same-process mixed-NaN comparison can change which NaN sign the compiler propagates even in a duplicated unmodified loop. The independently built generic streams matched in all four configurations. The permanent test uses its own modulo-addressed history and dense convolution.

| Loaded GCC VST3, 48 kHz | CLEAN median µs | Existing OPT pair µs | OPT with sparse decimation µs | Existing / sparse p99 µs |
| --- | ---: | ---: | ---: | ---: |
| Eco held / 64 | 167.86 | 168.38 | 151.63 | 366.6 / 337.9 |
| High resonance / 64 | 517.26 | 491.21 | 479.87 | 1129.9 / 1102.6 |
| Normal held / 64 | 308.96 | 280.44 | 269.96 | 651.2 / 613.3 |
| Two held instances / 129 | 1629.64 | 1509.48 | 1425.26 | 2166.4 / 2094.7 |
| Long release / 32 | 264.72 | 245.83 | 232.22 | 369.0 / 359.2 |
| Eco retrigger / 127 | 442.29 | 419.89 | 394.68 | 608.7 / 606.0 |
| Settled idle / 32 | 2.43 | 1.49 | 1.43 | 4.8 / 4.0 |

Each value is the median of six run statistics. All 126 captures matched stereo samples, complete component state and reported latency within each scene. Tail misses still occurred in high resonance and with two instances. Raw records include the wall and thread-CPU deadline classifications. These paired measurements use the experimental modules. The integrated release measurement and native qualification have separate source and binary identities.

### Circuit candidates

Native MSVC Release on the Windows 2022 runner evaluated cutoff once per 65,536 settled or high-resonance board samples, 65,497 times for alternating cutoff and 65,536 times for an evolving envelope. At the runner's default rounding mode, a compile-time reciprocal table matched all original outputs and board-state bytes across four trajectories, 65,536 evenly spaced CVs and 65,536 samples near integer and half-integer octave boundaries. Across nine alternating runs, isolated cutoff evaluation changed from 332.8 to 332.0 ns. Continuously modulated board processing changed from 1,397.9 to 1,400.0 ns. The series, FMA calls, scaling and Debug runtime path remain as qualified. [MSVC study and generated assembly](https://github.com/montronedsp/SWARAXT/actions/runs/46319395671)

The shipping-stage trial used the board's linear buffer, unit buffer gain and unit saturation softness. It retained the first stage's distinct attenuation, per-stage slew admission, finite recovery and feedback order. Both compilers produced identical original and specialized internal-state/trace hashes for 256,000 steps per compiler. Eight-iteration board medians increased on GCC and Clang. Complete-filter timings varied with quality and compiler. The generic production pole remains in use.

The solver starts each solve from a clamped pole output. Its previews stay in [−8, 8] and the update moves the estimate toward the preview. With a residual of at least 10⁻⁹, an update of 0.72 times that residual is hundreds of thousands of binary64 spacings at either bound. A finite estimate cannot keep its exact bits in that case. The counted Windows and Linux trajectories observed zero stationary updates before the existing convergence condition in 1,310,704 preview iterations per platform across four scenes. The original iteration and final commit remain intact.

Expanding all twenty double-double terms replaced the loop with straight-line code. Native MSVC medians across nine alternating runs moved from 332.7 to 328.7 ns for isolated cutoff, and from 1,397.3 to 1,392.9 ns for modulated board processing. The matched source/assembly listings show that the expansion zeroes the loop divides and increases static FMA call sites and stack accesses. All six output/state streams matched. The small marginal benefit does not justify the code footprint. [Exact expansion study](https://github.com/montronedsp/SWARAXT/actions/runs/46320726108)

Exposing immutable board traits increased the generated board processing function from 4,003 to 7,037 bytes on GCC and from 3,963 to 4,449 bytes on Clang. The extra inlining changed code layout even where a generic branch disappeared. The four shipping stages and the generic circuit tests share the original implementation.

### Explicit SIMD evaluation

The isolated x86 study compiled the same independent phases at the baseline SSE2 target and at AVX2 with GCC and Clang. Under matched AVX2 flags and disabled contraction, Clang produced the same packed and scalar multiply/add loop for portable C++ and SSE2 intrinsics. GCC's portable AVX2 build used shuffles and permutations to distribute products across independent sums. The explicit three-phase AVX implementation used a broadcast, one packed multiply/add chain and an unused fourth lane. The ordered decimator still requires a dependent sequential addition for every retained product. Preparing products ahead provided inconsistent marginal gains across the two compilers. An embedded AArch64 freestanding assembly check showed vector double multiplication and ordered additions in portable C++. No macOS build or runtime measurement was part of this repository study.

For the loaded comparison, a single research module selected portable, SSE2 or AVX2 phase functions during module initialization. The direct portable module provided a control for the indirect call itself. All modes matched full stereo and state hashes. Hardware cycle and reference-cycle counts include the complete process, plugin and host. Their ratio also varies with system power management.

| Confirmatory 48 kHz median µs | Direct portable | Dispatched portable | SSE2 | AVX2 |
| --- | ---: | ---: | ---: | ---: |
| Held, 64 frames | 273.5 | 272.9 | 314.9 | 282.4 |
| High resonance, 64 frames | 574.3 | 576.1 | 531.1 | 523.7 |
| Two instances, 129 frames | 1512.1 | 1457.4 | 1493.0 | 1493.3 |

The explicit phase kernels did not deliver a repeatable loaded-plugin improvement across the measured workloads. The shipping implementation uses portable C++ at its existing CPU baseline. No target-specific function or CPU-feature selection enters the shipping audio path.

### Integrated 1.4.0 candidate

The measured production Source tree is `6e03fe8b1592c3d53953e98d749a27405baa1959`. The loaded GCC Release module SHA-256 is `a4dafb3c166005d87d9c222a512662713fd76b735823692fb3c7c87a0c0e7891`. The final review also restores the authenticated Windows audit driver byte-for-byte and exercises the independent convolution regression in the standalone IR3109 board target. Removing the directed-rounding replay from a control build failed the targeted negative-zero test on both compilers. The source and binary hashes tie local timing to the reviewed implementation. Hosted reports use the full Git revision.

| Integrated 48 kHz workload | CLEAN median / p99 µs | Existing OPT pair median / p99 µs | Final median / p99 µs | Final / CLEAN median change | Final / CLEAN misses |
| --- | ---: | ---: | ---: | ---: | ---: |
| Settled idle | 2.23 / 8.31 | 1.31 / 3.84 | 1.30 / 4.43 | -41.8% | 0 / 0 |
| Held | 304.70 / 727.45 | 281.17 / 667.87 | 269.99 / 637.04 | -11.4% | 3 / 4 |
| Held, two instances | 1843.73 / 2918.31 | 1576.61 / 2434.45 | 1503.52 / 2468.50 | -18.5% | 123 / 625 |
| Wake/retrigger | 805.73 / 1132.03 | 744.45 / 1061.67 | 711.83 / 1022.97 | -11.7% | 5 / 4 |
| Eco | 469.55 / 684.57 | 476.37 / 664.12 | 426.64 / 641.75 | -9.1% | 1 / 1 |
| High resonance | 1489.65 / 2155.36 | 1419.93 / 2176.88 | 1333.41 / 1871.10 | -10.5% | 10 / 53 |
| Long release | 916.75 / 1409.38 | 819.50 / 1219.86 | 749.58 / 1192.34 | -18.2% | 2 / 6 |

One longer two-instance run favored the prior OPT pair at the tail. The integrated candidate recorded 442 misses in 11,200 callbacks against 229 for the pair, with 293 versus 145 callbacks over budget on the audio thread itself. Identical-binary labels and cycle ratios showed substantial run variance. A separate order-balanced isolation trial compared the pair, the pair plus sparse decimation, and the integrated candidate. Their 129-frame medians were 1,489.1, 1,409.5 and 1,409.9 µs, and p99s were 2,187.2, 2,130.4 and 2,099.2 µs. The two identical pair labels combined for 49 misses in 14,400 callbacks, including one run with 30 misses. The sparse-only and integrated modules recorded 12 and 11 misses out of 7,200 each. Audio digests matched. The earlier tail penalty did not reproduce. Both sets remain in the evidence.

Six order-balanced trials per module covered ten matrix points and six restored scenes. The records retain p50, p95, p99, p99.9, maximum, misses, thread CPU, clock overhead, AC state and temperature. Short runs have limited p99.9 resolution. Separate untimed byte captures matched stereo, component state and latency for all sixteen configurations. Native latency remains 384 samples. The full native, historical and direct differential artifacts must name the frozen candidate before release admission.

The workstation evidence is under `SWARAXT-OPT-builds/r2` and `SWARAXT-OPT-builds/final/evidence` on BUILD. From the R2 directory, `python -B build.py`, `python -B verify.py`, `python -B independent.py` and `python -B isa.py` reproduce the compiler and numerical studies. The recorded headers are independent of checkout head. `loaded.py` and `simd-confirm.py` reproduce the loaded comparisons from the saved measurement modules. The final `performance.py` authenticates the module and host before collecting the three-way matrix. The audit excludes research binaries from distribution.
