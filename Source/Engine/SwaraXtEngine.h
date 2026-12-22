// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "MidiOutputCapacity.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <limits>
#include <optional>
#include <vector>

namespace juce {
class MidiBuffer;
template <typename SampleType>
class AudioBuffer;
}  // namespace juce

#include "Engine/Filter/ShruthiSvf2p.h"
#include "Engine/Filter/SwaraXtFilter.h"
#include "Engine/DspBoard/BoardPostDacFilter.h"
#include "Engine/DspBoard/BoardProcessor.h"
#include "Engine/GrooveClock.h"
#include "Engine/HostTransport.h"
#include "Engine/ParameterCache.h"
#include "Engine/PatchBridge.h"
#include "Engine/SequencerMidiRoute.h"
#include "Tuning/PublishedTuning.h"
#include "Engine/SequenceState.h"
#include "Engine/SampleRate/HostResampler.h"
#include "Engine/FineFxStage.h"
#include "Engine/SampleRate/InternalSampleQueue.h"
#include "Engine/SampleRate/PolyphaseFirResampler.h"
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
#include "Engine/SampleRate/HybridHostResampler.h"
#endif

#include "avrlib/random.h"
#include "shruthi/audio_out.h"
#include "shruthi/midi_dispatcher.h"
#include "shruthi/part.h"
#include "shruthi/storage.h"

namespace swaraxt {

// The hybrid is the default from the native rate upward. The adaptive FIR
// remains the below-native fallback and the legacy architecture reference.
// The SRC study can override the FIR tap count or select its Hermite reference.
#ifndef SWARAXT_SRC_FIR_TAPS
#define SWARAXT_SRC_FIR_TAPS 256
#endif
#ifndef SWARAXT_SRC_FIR_PHASES
#define SWARAXT_SRC_FIR_PHASES 256
#endif
#ifndef SWARAXT_SRC_FIR_STOPBAND_DB
#define SWARAXT_SRC_FIR_STOPBAND_DB 100.0
#endif

#if SWARAXT_SRC_FIR_TAPS > 0
using DefaultHostRateConverter = PolyphaseFirResampler<SWARAXT_SRC_FIR_TAPS, SWARAXT_SRC_FIR_PHASES, true>;
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
using HostRateConverter = HybridHostResampler<DefaultHostRateConverter>;
#define SWARAXT_SRC_CONVERTER_INIT
#else
using HostRateConverter = DefaultHostRateConverter;
#define SWARAXT_SRC_CONVERTER_INIT { SWARAXT_SRC_FIR_STOPBAND_DB }
#endif
#else
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
#error The hybrid requires the FIR fallback for host rates below native.
#endif
using HostRateConverter = InternalSampleQueue;
#define SWARAXT_SRC_CONVERTER_INIT
#endif

#ifndef SWARAXT_ENABLE_DC_AUDIT_TAPS
#define SWARAXT_ENABLE_DC_AUDIT_TAPS 0
#endif

class SwaraXtEngine {
 public:
    static constexpr double kInternalSampleRate = 20000000.0 / 510.0;
    static constexpr int kOutputLatencyNativeSamples = InstrumentRateConverter::kLatency + SWARAXT_SRC_FIR_TAPS / 2;
    static int outputLatencyNativeSamples(double rate) noexcept
    {
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
        if (rate >= kInternalSampleRate)
            return InstrumentRateConverter::kLatency + HostRateConverter::kLatencyNative;
#else
        static_cast<void>(rate);
#endif
        return kOutputLatencyNativeSamples;
    }

    static bool supportsHostSampleRate(double rate) noexcept {
        return std::isfinite(rate) && rate >= 8000.0 && rate <= 384000.0;
    }
    static constexpr int kAudioBlockSize = 40;
    static constexpr int kMaxPendingMidi = 512;

#if defined(SWARAXT_ENABLE_MANUAL_SWITCH_TESTS)
    struct ManualSwitchSample {
        float raw = 0, gain = 1, output = 0;
        int phase = 0;
        bool dual = false;
        bool processed = false;
    };
#endif
#if defined(SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS) && SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS
    struct DebugBlockCapture {
        float rawOsc1[kAudioBlockSize] {};
        float rawOsc2[kAudioBlockSize] {};
        float postShruthiMixer[kAudioBlockSize] {};
        float analogInput[kAudioBlockSize] {};
        float filterOutput[kAudioBlockSize] {}; // completed analog path, includes IR3109 VCA
        float postVca[kAudioBlockSize] {};
        float vcaTarget[kAudioBlockSize] {};
        float vcaGain[kAudioBlockSize] {}; // reconstructed CV at final oversampled substep, before decimation
#if SWARAXT_ENABLE_DC_AUDIT_TAPS
        float preFx[kAudioBlockSize] {};
        float rawFx[kAudioBlockSize] {};
        bool activeFx = false;
#endif
#if defined(SWARAXT_ENABLE_MANUAL_SWITCH_TESTS)
        ManualSwitchSample manualSwitch[kAudioBlockSize] {};
#endif
#if defined(SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS)
        float dualUndelayed[kAudioBlockSize] {}; // complete Dual output/VCA before compensation
#endif
        bool hdRenderer = false;
        int samples = 0;
        uint32_t nativeBlockIndex = 0;
        uint8_t lfo1 = 0;
        uint8_t lfo2 = 0;
        uint8_t env1 = 0;
        uint8_t env2 = 0;
        int16_t oscCoarse = 0;
        int16_t oscFine = 0;
        int16_t cutoff = 0;
        int16_t resonance = 0;
        int16_t vca = 0;
    };

    using DebugTapSink = void (*)(void*, const DebugBlockCapture&);
#endif

#if SWARAXT_ENABLE_DC_AUDIT_TAPS
    // Chronological host-rate observation immediately around DcBlocker::process.
    // Test builds only. Does not alter production arithmetic.
    struct HostDcAuditSample {
        uint64_t hostIndex = 0;
        float preBlocker = 0.0f;
        float postBlocker = 0.0f;
        uint8_t effect = 0;
        bool dual = false;
        bool dormant = false;
        bool srcSample = false;
        bool dcDrain = false;
        bool blockerApplied = false;
        bool panicDeclick = false;
    };
    using HostDcAuditSink = void (*)(void*, const HostDcAuditSample&);
    void setHostDcAuditSink(void* context, HostDcAuditSink sink) noexcept
    {
        hostDcAuditContext_ = context;
        hostDcAuditSink_ = sink;
    }
#endif

#if defined(SWARAXT_ENABLE_IDLE_CPU_TESTS) && SWARAXT_ENABLE_IDLE_CPU_TESTS
    struct CpuProfile {
        uint64_t processNanoseconds = 0;
        uint64_t midiAndClockNanoseconds = 0;
        uint64_t nativeVoiceNanoseconds = 0;
        uint64_t filterNanoseconds = 0;
        uint64_t srcAndOutputNanoseconds = 0;
        uint64_t nativeBlocksRendered = 0;
        uint64_t dormantControlBlocksAdvanced = 0;
        uint64_t dormantHostSamplesSkipped = 0;
        uint64_t filterSamplesProcessed = 0;
        uint64_t hostSamplesProduced = 0;
        uint64_t dcDrainHostSamples = 0;
    };

    void resetCpuProfileForTests() noexcept { cpuProfile_ = {}; }
    const CpuProfile& cpuProfileForTests() const noexcept { return cpuProfile_; }
#endif

    explicit SwaraXtEngine(
        avrlib_hd::SynthesisRenderer renderer = avrlib_hd::SynthesisRenderer::original);
    SwaraXtEngine(const SwaraXtEngine&) = delete;
    SwaraXtEngine& operator=(const SwaraXtEngine&) = delete;
    SwaraXtEngine(SwaraXtEngine&&) = delete;
    SwaraXtEngine& operator=(SwaraXtEngine&&) = delete;

    void prepare(double hostSampleRate, int maxBlockSize);
    void reset();
    void resetResampler() noexcept;
    void touchModulationRates() noexcept;
    void bindParameters(ParameterCache& cache) noexcept { parameterCache_ = &cache; }
    void bindSequenceState(SequenceState& state) noexcept { sequenceState_ = &state; }
    void applyParameters();
    bool captureSequence(SequenceSnapshot& sequence, uint32_t& revision) const noexcept;
    void applyParameters(const SequenceSnapshot& sequence, uint32_t revision);
    uint8_t appliedSequencerPitchModeForTests() const noexcept { return appliedSequence_.pitchMode; }
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
    const SequenceSnapshot& appliedSequenceForTests() const noexcept { return appliedSequence_; }
#endif
    double boardTailSeconds() const noexcept { return boardTailSeconds_.load(std::memory_order_relaxed); }
    const board::BoardControl& boardControlsForTests() const noexcept { return activeBoard_; }
    const board::BoardProcessor& boardProcessorForTests() const noexcept { return boardProcessor_; }

    void process(const juce::MidiBuffer& midi,
                 juce::AudioBuffer<float>& buffer,
                 int startSample,
                 int numSamples,
                 const HostTransportSnapshot& transport = HostTransportSnapshot {},
                 juce::MidiBuffer* midiOut = nullptr,
                 bool adoptControls = true,
                 const SequenceSnapshot* sequence = nullptr,
                 uint32_t revision = 0, bool resetRequested = false);
    void releaseMidiInput(const juce::MidiBuffer& midi) noexcept;
    void clearSequencerMidiOutput() noexcept;
    bool loadTuningBytes(const uint8_t* data, size_t size);
    bool loadBuiltinTuning(int index);
    enum class TuningResult { success, invalid, unsupported, busy, unavailable };
    // Control-thread reservation. Destruction aborts an unpublished reservation.
    class TuningReservation {
    public:
        TuningReservation() = default;
        ~TuningReservation();
        TuningReservation(const TuningReservation&) = delete;
        TuningReservation& operator=(const TuningReservation&) = delete;
        void publish();
    private:
        friend class SwaraXtEngine;
        SwaraXtEngine* owner_ = nullptr;
        int slot_ = -1, builtin_ = -1;
        tuning::PublishedTuning decoded_;
        std::vector<uint8_t> bytes_;
    };
    TuningResult reserveTuning(const uint8_t* data, size_t size, TuningReservation& reservation,
                              int builtin = -1);
    TuningResult reserveBuiltinTuning(int index, TuningReservation& reservation);
    int builtinTuningCount() const noexcept;
    const char* builtinTuningName(int index) const noexcept;
    int activeBuiltinTuning() const noexcept { return builtinTuningIndex_.load(std::memory_order_relaxed); }
    juce::String activeTuningName() const;
    void copyActiveTuningDegrees(int16_t* midiDegree, int count, bool* midiMapped = nullptr) const noexcept;
    SequenceState::ScaleRandomView scaleRandomView() const noexcept;
    double hzForActiveDegree(int degree) const noexcept;
    tuning::PublishedTuning::QuantizedPitch quantizeActiveHz(double sourceHz) const noexcept;
    std::vector<uint8_t> tuningBytesForState() const;
#if defined(SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS)
    enum class TuningPoint { audioObserved, audioExiting, writerSelected, queryObserved, queryValidated };
    using TuningHook = void (*)(void*, TuningPoint, int) noexcept;
    void setTuningHook(TuningHook hook, void* context) noexcept { tuningHook_ = hook; tuningHookContext_ = context; }
    const tuning::PublishedTuning& stableTuningForTests() const noexcept { return *stableTuning_; }
    bool pinTuningForTests(const tuning::PublishedTuning*& tuning, int& claim) const noexcept { return pinPublished(tuning, claim); }
    void unpinTuningForTests(int claim) const noexcept { unpinPublished(claim); }
    int publishedTuningForTests() const noexcept { return publishedTuning_.load(std::memory_order_seq_cst); }
#endif

    SwaraXtFilter& filter() noexcept { return filter_; }
    float knobCutoffTrimBytesForTests() const noexcept { return knobCutoffTrimBytes_; }
    const SwaraXtFilter& filter() const noexcept { return filter_; }

    // Experimental native-rate Shruthi Dual-SVF. Default off: Classic.
    // Requests publish a packed atomic selection. The audio thread owns DSP application.
    void requestFilterSelection(ExperimentalSvfSelection next) noexcept
    {
        experimentalSvfControl_.request(next);
    }
    const ExperimentalSvfSelection& appliedFilterSelectionForTests() const noexcept
    {
        return appliedExperimentalSvfSelection_;
    }
    void setExperimentalSvfEnabledForTests(bool enabled) noexcept
    {
        experimentalSvfControl_.patch([enabled](ExperimentalSvfSelection& s) { s.enabled = enabled; });
    }
    bool experimentalSvfEnabledForTests() const noexcept
    {
        return experimentalSvfControl_.selection().enabled;
    }
    void setExperimentalSvfModeForTests(ShruthiSvf2pMode mode) noexcept
    {
        experimentalSvfControl_.patch([mode](ExperimentalSvfSelection& s) { s.mode1 = mode; });
    }
    void setExperimentalSvfMode2ForTests(ShruthiSvf2pMode mode) noexcept
    {
        experimentalSvfControl_.patch([mode](ExperimentalSvfSelection& s) { s.mode2 = mode; });
    }
    void setExperimentalSvfRoutingForTests(ShruthiSvfDualRouting routing) noexcept
    {
        experimentalSvfControl_.patch([routing](ExperimentalSvfSelection& s) { s.routing = routing; });
    }
    ExperimentalSvfSelection experimentalSvfSelection() const noexcept
    {
        return experimentalSvfControl_.selection();
    }
    void setExperimentalSvfControl2(ShruthiSvfSection2Control control) noexcept
    {
        experimentalSvfControl_.patch([control](ExperimentalSvfSelection& s) { s.control2 = control; });
    }
    void setExperimentalSvfCutoff2(int value) noexcept
    {
        experimentalSvfControl_.patch([value](ExperimentalSvfSelection& s) {
            s.cutoff2 = static_cast<std::uint8_t>(std::clamp(value, 0, 127));
        });
    }
    void setExperimentalSvfResonance2(int value) noexcept
    {
        experimentalSvfControl_.patch([value](ExperimentalSvfSelection& s) {
            s.resonance2 = static_cast<std::uint8_t>(std::clamp(value, 0, 63));
        });
    }
    ShruthiSvf2p& experimentalSvfForTests() noexcept { return experimentalSvf_.section1(); }
    const ShruthiSvf2p& experimentalSvfForTests() const noexcept { return experimentalSvf_.section1(); }
    ShruthiSvfDual& experimentalSvfDualForTests() noexcept { return experimentalSvf_; }
    const ShruthiSvfDual& experimentalSvfDualForTests() const noexcept { return experimentalSvf_; }
    void setFilterQuality(FilterQuality quality) noexcept
    {
        requestedFilterQuality_.store(static_cast<uint8_t>(quality), std::memory_order_relaxed);
    }
    FilterQuality filterQuality() const noexcept
    {
        return static_cast<FilterQuality>(requestedFilterQuality_.load(std::memory_order_relaxed));
    }
    // One self-contained observation: zero is inactive, 1..16 are sequence steps.
    int sequencePlaybackStep() const noexcept
    {
        return static_cast<int>(sequencePlayback_.load(std::memory_order_relaxed)) - 1;
    }
    void clearSequencePlayback() noexcept { sequencePlayback_.store(0, std::memory_order_relaxed); }

    shruthi::Part& shruthiPart() noexcept { return part_; }
    const shruthi::Part& shruthiPart() const noexcept { return part_; }
    uint16_t randomStateForTests() const noexcept { return random_.state(); }
    uint8_t advanceRandomForTests() noexcept { return random_.GetByte(); }
#if defined(SWARAXT_ENABLE_HOST_CLOCK_TESTS)
    uint64_t hostClockEventCountForTests() const noexcept { return hostClockEventCount_; }
    struct ClockTrace {
        enum Kind { clock, noteOn, noteOff, midiOn, midiOff };
        Kind kind;
        uint64_t sample;
        uint64_t nextTick;
        double ppq;
        double tickPpq;
        uint64_t nativeBlock;
        int queueDepth;
        int midiLead;
        int step;
        int prescaler;
        int note;
    };
    using ClockTraceSink = void (*)(void*, const ClockTrace&) noexcept;
    void setClockTrace(void* context, ClockTraceSink sink) noexcept
    {
        clockTraceContext_ = context;
        clockTraceSink_ = sink;
    }
#endif
    double hostTickPpqForTests(uint64_t tick) const noexcept { return hostTickPpq(tick); }
#if defined(SWARAXT_ENABLE_IDLE_CPU_TESTS) && SWARAXT_ENABLE_IDLE_CPU_TESTS
    enum class FirmwareLifecycle { legacy, continuous, optimized };
    void setFirmwareLifecycleForTests(FirmwareLifecycle lifecycle) noexcept;
    bool usesOptimizedFirmwareForTests() const noexcept { return optimizeSilentState(); }
    bool dormantForTests() const noexcept { return dormant_; }
    bool drainingForTests() const noexcept { return drainingToDormant_; }
    bool dcDrainingForTests() const noexcept { return dcDrainingToDormant_; }
    bool terminalFxBiasForTests() const noexcept { return terminalFxBias_.has_value(); }
    void setDormancyEnabledForTests(bool enabled) noexcept
    {
        dormancyEnabledForTests_ = enabled;
        if (! enabled)
        {
            dormant_ = false;
            drainingToDormant_ = false;
            dcDrainingToDormant_ = false;
            dcDrainSamples_ = 0;
        }
    }
#endif
#if defined(SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS) && SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS
    void setDebugTapSink(void* context, DebugTapSink sink) noexcept
    {
        debugTapContext_ = context;
        debugTapSink_ = sink;
    }
    uint32_t debugInternalBlockCount() const noexcept { return debugInternalBlockCount_; }
#endif

 private:
#if defined(SWARAXT_ENABLE_MIDI_SCHEDULER_TESTS)
    friend struct SequencerMidiTestAccess;
#endif
    FilterQuality renderFilterQuality() noexcept
    {
        if (adoptControls_)
            admittedFilterQuality_ = filterQuality();
        return admittedFilterQuality_;
    }
    ExperimentalSvfSelection renderFilterSelection() noexcept
    {
        if (adoptControls_)
            admittedFilterSelection_ = experimentalSvfControl_.selection();
        return admittedFilterSelection_;
    }
    ExperimentalSvfSelection admittedFilterSelection_ {};
    bool adoptControls_ = true;
    FilterQuality admittedFilterQuality_ = FilterQuality::normal;
#if defined(SWARAXT_ENABLE_MANUAL_SWITCH_TESTS)
    friend struct ManualSwitchTestAccess;
    ManualSwitchSample manualSwitchSample_;
#endif
#if defined(SWARAXT_ENABLE_FILTER_QUALITY_TESTS)
    friend struct FilterQualityTestAccess;
#endif
    struct PendingMidi {
        int sampleOffset = 0;
        uint8_t status = 0;
        uint8_t data1 = 0;
        uint8_t data2 = 0;
    };

    void renderInternalBlock();
#if defined(SWARAXT_ENABLE_IDLE_CPU_TESTS) && SWARAXT_ENABLE_IDLE_CPU_TESTS
    FirmwareLifecycle firmwareLifecycle_ = FirmwareLifecycle::optimized;
    bool continuousFirmware() const noexcept { return firmwareLifecycle_ != FirmwareLifecycle::legacy; }
    bool optimizeSilentState() const noexcept { return firmwareLifecycle_ == FirmwareLifecycle::optimized; }
#else
    static bool continuousFirmware() noexcept { return true; }
    static bool optimizeSilentState() noexcept { return true; }
#endif
    bool silentSrcHistory_ = false;
    void fillInternalQueue(bool checkDormant);
    float processSelectedFilterSample(float mixer, float vcaTarget, bool zeroSignalHistory = false) noexcept;
    float selectedFilterVca() const noexcept;
    bool selectedFilterTailActive() const noexcept;
    bool firmwareVcaStaysClosed() const noexcept;
    void updateBoardAtBlockBoundary() noexcept;
    void resetBoardState() noexcept;
    void publishBoardTail() noexcept;
    bool boardRequiresAudio() const noexcept;
    float nextBoardGain() noexcept;
    void advanceDormantControl();
    void updateDormantWakeState();
    void enterDormant() noexcept;
    bool voiceRequiresAudio() const noexcept;
    bool patchRequiresAudioSource() const noexcept;
    void dispatchMidi(const PendingMidi& event);
    void applyEmergencySilence() noexcept;
    void collectMidiEvents(juce::MidiBufferIterator& cursor, const juce::MidiBufferIterator& end,
                           int startSample, int numSamples);
    void updateFilterFromShruthi();
    void applyPendingFilterQuality(bool bankChangeRequested) noexcept;
    void applyExperimentalSvfSelection() noexcept;
    void applyExperimentalSvfSelection(const ExperimentalSvfSelection& next) noexcept;
    void updateManualFilterSelection(const ExperimentalSvfSelection& next) noexcept;
    void snapFilterQuality() noexcept;
    void startQualityFadeOut() noexcept;
    void setMasterTarget(float value) noexcept;
    void snapMasterGain(float value) noexcept;
    float nextMasterGain() noexcept;
    float nextQualityGain() noexcept;
    void setPostMixerTarget(float linear) noexcept;
    void snapPostMixerGain(float linear) noexcept;
    float nextPostMixerGain() noexcept;
    void readSynthesisRenderer() noexcept;
    void adoptSynthesisRendererAtBoundary(bool silent = false) noexcept;
    float nextSynthesisInputGain() noexcept;
    void updateHostLfoRates(double bpm) noexcept;
    void prepareHostClock(const HostTransportSnapshot& transport, int numSamples) noexcept;
    void resetHostState() noexcept;
    double hostTickPpq(uint64_t tick) const noexcept;
    uint64_t hostClockTickAtPpq(double ppq) const noexcept;
    uint32_t currentHostTimingKey() const noexcept;
    void installSequencerMidiTap() noexcept;
    static void sequencerNoteOnTap(void* context, uint8_t note, uint8_t velocity, uint8_t external) noexcept;
    static void sequencerNoteOffTap(void* context, uint8_t note) noexcept;
    void onSequencerNoteOn(uint8_t identity, uint8_t velocity, uint8_t external) noexcept;
    void onSequencerNoteOff(uint8_t identity) noexcept;
    bool enqueueScheduledMidi(uint64_t sample, bool noteOn, uint8_t note, uint8_t velocity,
                              uint8_t channel) noexcept;
    bool scheduleSequencerMidi(bool noteOn, uint8_t note, uint8_t velocity, uint8_t channel) noexcept;
    void flushSequencerMidi(juce::MidiBuffer& output, int numSamples) noexcept;
    void releaseHeldSequencerNotes(uint64_t sample) noexcept;
    void forceFlushSequencerMidiRelease(uint64_t sample) noexcept;
    void retryHeldSequencerMidiRelease() noexcept;
    int sequencerMidiLeadSamples() const noexcept;
    int outputMidiChannel() const noexcept;
    uint8_t heldOutputChannel(uint8_t external) const noexcept;

    shruthi::HostAudioRing audioRing_;
    avrlib_hd::SynthesisRenderer requestedRenderer_;
    int synthesisFadeLevel_ = kAudioBlockSize;
    avrlib::Random random_;
    struct ScheduledMidi {
        uint64_t sample = 0;
        uint8_t note = 0;
        uint8_t velocity = 0;
        uint8_t noteOn = 0;
        uint8_t channel = 1;
    };
    static constexpr int kMaxScheduledMidi = 128;
    static_assert(kMaxScheduledMidi * (3 + sizeof(int32_t) + sizeof(uint16_t))
                      <= kMidiOutputReserveBytes,
                  "Scheduled MIDI must fit supported wrapper storage");

    shruthi::MidiDispatcher midiDispatcher_;
    bool sequencerMidiAllowed_ = false;
    bool releaseSequencerMidi_ = false;
    bool retrySequencerMidiRelease_ = false;
    int renderHostCursor_ = 0;
    uint64_t hostBlockOrigin_ = 0;
    std::array<uint8_t, 128> heldMidi_ {};
    // Channel captured at Note On. Note Off must use this, never the live parameter.
    std::array<uint8_t, 128> heldMidiChannel_ {};
    std::array<uint8_t, 128> identityExternal_ {};
    std::array<uint8_t, 128> externalOwners_ {};
    std::array<ScheduledMidi, kMaxScheduledMidi> scheduledMidi_ {};
    int scheduledMidiCount_ = 0;
    juce::MidiBuffer* midiOutput_ = nullptr;
    // With an observation distinct from the old latch, one successor occupies
    // all three protected indices. A fourth slot would break this bridge.
    static constexpr int kTuningSlots = 3;
    static constexpr int kSnapshotClaims = 2;
    static_assert(std::atomic<int>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
    // Heap slots keep the processor off a large stack frame. Allocated once
    // in the constructor and never resized. Audio reads only an immutable slot.
    std::array<std::unique_ptr<tuning::PublishedTuning>, kTuningSlots> tuningSlots_;
    // Stable copy installed into the sequencer/input consumers. The audio
    // thread fills it while it owns the latched slot. Part never keeps a
    // pointer into a slot the writer is allowed to recycle.
    std::unique_ptr<tuning::PublishedTuning> stableTuning_;
    std::atomic<int> publishedTuning_ { 0 };
    std::atomic<int> tuningSlotThisBlock_ { 0 };
    // Retains the preceding publication while active. An idle writer may fold
    // it to the current publication; the latch persists across callbacks.
    std::atomic<int> retiredTuning_ { 0 };
    // Off-audio readers pin a slot here for the duration of one copy.
    // -1 means the claim is free. The writer will not recycle a pinned slot.
    mutable std::array<std::atomic<int>, kSnapshotClaims> snapshotClaims_;
    std::atomic<bool> tuningAudioActive_ { false };
    std::atomic<bool> tuningWriteBusy_ { false };
    std::atomic<int> builtinTuningIndex_ { 0 };
    bool scaleRouteActive_ = false;
    bool quantizedRouteActive_ = false;
    // State serialization and tuning imports are non-audio operations. Audio
    // reads the immutable slots above and never acquires this mutex.
    mutable std::mutex tuningBytesMutex_;
    std::vector<uint8_t> tuningBytes_;
    bool publishTuningBytes(const uint8_t* data, size_t size, int builtinIndex, bool initializing = false);
    void latchPublishedTuning() noexcept;
    int freeTuningSlot(int published, int latched, int retired) const noexcept;
    bool snapshotClaimed(int slot) const noexcept;
    bool pinPublished(const tuning::PublishedTuning*& tuning, int& claim) const noexcept;
    void unpinPublished(int claim) const noexcept;
    void installSequencerTuning(const int16_t* degrees, const int32_t* quantizedUnits) noexcept;
#if defined(SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS)
    void tuningPoint(TuningPoint point, int slot = -1) const noexcept
    {
        if (tuningHook_ != nullptr) tuningHook_(tuningHookContext_, point, slot);
    }
    TuningHook tuningHook_ = nullptr;
    void* tuningHookContext_ = nullptr;
#endif
    shruthi::Storage storage_;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> sequencePlayback_ { 0 };
    shruthi::Part part_;
    PatchBridge patchBridge_;
    SequenceState* sequenceState_ = nullptr;
    uint32_t appliedSequenceRevision_ = std::numeric_limits<uint32_t>::max();
    SequenceSnapshot appliedSequence_;
    // Last pitch mode taken from a capture that succeeded. Audio routing uses
    // this when a later capture finds a writer in progress.

    HostRateConverter internalQueue_ SWARAXT_SRC_CONVERTER_INIT;
    DcBlocker dcBlocker_;
    std::optional<float> terminalFxBias_; // Proven post-DAC level before the settled master gain.
    // Host samples of Classic FX-Off SRC flush still requiring DC protection.
    // Dual and FX-active paths keep this armed; it counts down only while the
    // selected path is Classic with effects genuinely inactive.
    int hostDcProtectionRemaining_ = 0;
    int hostDcProtectionGuardSamples_ = 0;
    bool hostDcBlockerEngaged_ = true;
    int panicDeclickLength_ = 1;
    int panicDeclickRemaining_ = 0;
    float panicDeclickStart_ = 0.0f;
    float lastHostSample_ = 0.0f;
    SwaraXtFilter filter_;
    ShruthiSvfDual experimentalSvf_;
    // Audio-owned, after the complete Dual VCA and before shared effects/SRC.
    // Read before overwriting: input sample zero emerges after the Classic reference delay.
    struct DualOutputDelay {
        static constexpr uint32_t kSamples = InstrumentRateConverter::kLatency;
        std::array<float, kSamples> samples {};
        uint32_t cursor = 0;
        uint32_t pending = 0; // Zero-input ticks until the last nonzero is delivered.
        void reset() noexcept { samples.fill(0.0f); cursor = pending = 0; }
        float process(float input) noexcept
        {
            if (! std::isfinite(input)) input = 0.0f;
            const float output = samples[cursor];
            samples[cursor] = input;
            cursor = (cursor + 1u) % kSamples;
            if (input != 0.0f) pending = kSamples;
            else if (pending != 0) --pending;
            return output;
        }
        bool tailActive() const noexcept { return pending != 0; }
    } dualOutputDelay_;
#if defined(SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS)
    friend struct DualSvfLatencyTestAccess;
#endif
    ExperimentalSvfControl experimentalSvfControl_;
    ExperimentalSvfSelection appliedExperimentalSvfSelection_;
    bool experimentalSvfEnabled_ = false;
    // One selected processing path. MutedPreparation with zero remaining
    // waits for the next native boundary before changing/resetting that path.
    enum class ManualSwitchPhase : uint8_t { stable, fadeOut, mutedPreparation, fadeIn };
    ManualSwitchPhase manualSwitchPhase_ = ManualSwitchPhase::stable;
    int manualSwitchRemaining_ = 0;
    static constexpr int kManualSwitchFadeSamples = 157;
    static constexpr int kManualSwitchPreparationSamples = 512;
    board::BoardProcessor boardProcessor_;
    FineFxStage fineFx_;
    bool requestedFineFx_ = false, activeFineFx_ = false;
    // Native-rate v03 post-DAC coloration. Runs only while a DSP effect is active.
    board::BoardPostDacFilter postDacFilter_;
    board::BoardControl requestedBoard_, activeBoard_;
    static_assert(std::atomic<double>::is_always_lock_free, "Host tail publication must be realtime lock-free");
    std::atomic<double> boardTailSeconds_ { 0.0 };
    enum class BoardFadePhase : uint8_t { stable, fadeOut, switchPending, fadeIn };
    BoardFadePhase boardFadePhase_ = BoardFadePhase::stable;
    float boardGain_ = 1.0f, boardGainIncrement_ = 0.0f;
    int boardFadeRemaining_ = 0;
    bool snapBoardOnApply_ = true, boardWake_ = false;
    std::uint8_t boardTempo_ = 120;
    std::atomic<uint8_t> requestedFilterQuality_ {
        static_cast<uint8_t>(FilterQuality::normal)
    };
    FilterQuality appliedFilterQuality_ { FilterQuality::normal };
    FilterQuality pendingFilterQuality_ { FilterQuality::normal };
    enum class QualityFadePhase : uint8_t { stable, fadeOut, fadeIn };
    QualityFadePhase qualityFadePhase_ { QualityFadePhase::stable };
    // A bank request freezes the current cycle until a unity-gain boundary,
    // including when the request reverses before that boundary is reached.
    bool qualityBankAdmission_ = false;
    float qualityGain_ = 1.0f;
    float qualityGainIncrement_ = 0.0f;
    int qualityRampSamples_ = 1;
    int qualitySamplesRemaining_ = 0;

    ParameterCache* parameterCache_ = nullptr;

    // Fixed capacity — never allocate on the audio thread.
    std::array<PendingMidi, kMaxPendingMidi> pendingMidi_ {};
    int pendingMidiCount_ = 0;

    double hostSampleRate_ = 44100.0;
    float masterGainCurrent_ = 0.85f;
    float masterGainTarget_ = 0.85f;
    float masterGainIncrement_ = 0.0f;
    int masterRampSamples_ = 1;
    int masterSamplesRemaining_ = 0;
    bool snapMasterOnApply_ = true;
    float vcaCvState_ = 0.0f;
    void resetVcaReconstruction() noexcept {
        vcaCvState_ = 0;
    }
    float postMixerGainCurrent_ = 1.0f;
    float postMixerGainTarget_ = 1.0f;
    float postMixerGainIncrement_ = 0.0f;
    int postMixerRampSamples_ = 1;
    int postMixerSamplesRemaining_ = 0;
    float knobCutoffTrimBytes_ = 0.0f;
    float filterKeyTrack_ = 0.5f;
    int midiChannel_ = 1;
    int midiInputMode_ = 0;
    bool prepared_ = false;
    bool dormant_ = true;
    bool drainingToDormant_ = false;
    bool dcDrainingToDormant_ = false;
    uint64_t dcDrainSamples_ = 0;
    uint64_t maxDcDrainSamples_ = 0;
    double dormantNativeSamples_ = 0.0;
    bool lfoSync_[2] {};
    int lfoDivision_[2] { 3, 3 };
    bool sequencerHostSync_ = false;
    int sequencerSwing_ = 0;
    uint32_t hostTimingKey_ = 0xffffffffu;
    bool hostTransportWasPlaying_ = false;
    bool hostClockNeedsAlignment_ = true;
    uint64_t nextHostClockTick_ = 0;
    double nextHostClockPpq_ = 0.0;
    groove::HostTimeline hostTimeline_;
    double blockStartPpq_ = 0.0;
    double expectedNextPpq_ = 0.0;
    double fallbackPpq_ = 0.0;
    double blockPpqPerSample_ = 0.0;
#if defined(SWARAXT_ENABLE_HOST_CLOCK_TESTS)
    uint64_t hostClockEventCount_ = 0;
    uint64_t clockTraceNativeBlock_ = 0;
    void* clockTraceContext_ = nullptr;
    ClockTraceSink clockTraceSink_ = nullptr;
    void traceClock(ClockTrace::Kind kind, int note = -1) const noexcept;
#endif

#if defined(SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS) && SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS
    void* debugTapContext_ = nullptr;
    DebugTapSink debugTapSink_ = nullptr;
    uint32_t debugInternalBlockCount_ = 0;
#endif
#if SWARAXT_ENABLE_DC_AUDIT_TAPS
    void* hostDcAuditContext_ = nullptr;
    HostDcAuditSink hostDcAuditSink_ = nullptr;
    uint64_t hostDcAuditIndex_ = 0;
#endif
#if defined(SWARAXT_ENABLE_IDLE_CPU_TESTS) && SWARAXT_ENABLE_IDLE_CPU_TESTS
    CpuProfile cpuProfile_ {};
    bool dormancyEnabledForTests_ = true;
#endif
};

}  // namespace swaraxt
