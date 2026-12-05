// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>

#include <atomic>
#include <vector>

#include "Engine/ParameterCache.h"
#include "Engine/HostTransport.h"
#include "Engine/SwaraXtEngine.h"
#include "Engine/SequenceState.h"
#include "Plugin/SwaraXtParameterLayout.h"
#include "Plugin/ShruthiFactoryPresetData.h"
#include "Plugin/ApvtsFactoryPresetData.h"
class SwaraXtAudioProcessor : public juce::AudioProcessor,
                              private juce::AudioProcessorValueTreeState::Listener {
 public:
    struct PresetEntry {
        juce::String name;
        juce::File file;
        int factoryIndex = -1;
        bool isFactory = false;
    };

    explicit SwaraXtAudioProcessor(
        avrlib_hd::SynthesisRenderer renderer = avrlib_hd::SynthesisRenderer::original,
        juce::File qualityPreferences = {});
    ~SwaraXtAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    // Expose base processBlock overloads; float override remains the active path.
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override
    {
        return swaraxt::kUserFactoryPresetStart
            + static_cast<int>(swaraxt::kUserFactoryPresetCount);
    }
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    enum class RestoreResult {
        success, defaultTuning, invalid, reentrant, tuningBusy, tuningUnavailable, preparationFailed, incomplete, uncertain
    };
    RestoreResult lastRestoreResult() const noexcept { return lastRestoreResult_.load(std::memory_order_relaxed); }

    struct RestoreNotification {
        RestoreResult result = RestoreResult::success;
        uint64_t revision = 0;
    };
    RestoreNotification restoreNotification() const noexcept;
    void acknowledgeRestoreNotification(RestoreNotification notification) noexcept;

    juce::AudioProcessorValueTreeState& getApvts() { return apvts_; }
    const juce::AudioProcessorValueTreeState& getApvts() const { return apvts_; }
    swaraxt::SwaraXtEngine& engineForTests() noexcept { return engine_; }
    const swaraxt::SwaraXtEngine& engineForTests() const noexcept { return engine_; }
    swaraxt::SequenceState& sequenceState() noexcept { return sequenceState_; }
    const swaraxt::SequenceState& sequenceState() const noexcept { return sequenceState_; }
    int sequencePlaybackStep() const noexcept { return engine_.sequencePlaybackStep(); }
    bool sequenceLocked() const noexcept { return sequenceLocked_.load(std::memory_order_relaxed); }
    void setSequenceLocked(bool locked) noexcept { sequenceLocked_.store(locked, std::memory_order_relaxed); }
    bool loadTuningBytes(const void* data, size_t size) { return engine_.loadTuningBytes(static_cast<const uint8_t*>(data), size); }
    // Control-thread import; all parsing completes before tuning publication.
    bool importTuningFile(const juce::File& file, const juce::File& keyboard, juce::String& error);
    bool loadBuiltinTuning(int index) { return engine_.loadBuiltinTuning(index); }
    int builtinTuningCount() const noexcept { return engine_.builtinTuningCount(); }
    const char* builtinTuningName(int index) const noexcept { return engine_.builtinTuningName(index); }
    int activeBuiltinTuning() const noexcept { return engine_.activeBuiltinTuning(); }
    juce::String activeTuningName() const { return engine_.activeTuningName(); }
    void copyTuningDegrees(int16_t* midiDegree, int count, bool* midiMapped = nullptr) const noexcept { engine_.copyActiveTuningDegrees(midiDegree, count, midiMapped); }
    swaraxt::SequenceState::ScaleRandomView scaleRandomView() const noexcept { return engine_.scaleRandomView(); }
    double hzForActiveDegree(int degree) const noexcept { return engine_.hzForActiveDegree(degree); }
    swaraxt::tuning::PublishedTuning::QuantizedPitch quantizeActiveHz(double sourceHz) const noexcept
    {
        return engine_.quantizeActiveHz(sourceHz);
    }

    swaraxt::SequenceState::NoteRange randomNoteRange() const noexcept
    {
        const auto packed = randomNoteRange_.load(std::memory_order_relaxed);
        return { static_cast<int>(packed & 255u) - 48, static_cast<int>(packed >> 8) };
    }
    void setRandomNoteRange(swaraxt::SequenceState::NoteRange range) noexcept
    {
        const auto lower = static_cast<unsigned>(juce::jlimit(-48, 0, range.lower) + 48);
        const auto upper = static_cast<unsigned>(juce::jlimit(0, 48, range.upper));
        randomNoteRange_.store(lower | (upper << 8), std::memory_order_relaxed);
    }

    std::vector<PresetEntry> getPresetEntries() const;
    bool loadPresetEntry(const PresetEntry& entry, juce::String& error);
    // User preset files are read only up to this size. Host setStateInformation
    // is a separate, already-bounded buffer and does not use this ceiling.
    static constexpr juce::int64 maxUserPresetFileBytes = 1024 * 1024;
    bool saveUserPreset(const juce::String& name, bool overwrite, juce::String& error);
    juce::String currentPresetName() const;
    bool currentPresetIsUser() const;
    juce::File userPresetDirectory() const;
    void setUserPresetDirectoryForTests(const juce::File& directory);
    void setFilterQuality(swaraxt::FilterQuality quality) noexcept { engine_.setFilterQuality(quality); }
    void selectFilterQuality(swaraxt::FilterQuality quality);
    swaraxt::ExperimentalSvfSelection experimentalSvfSelection() const noexcept
    {
        return engine_.experimentalSvfSelection();
    }
    void setFilterSelection(swaraxt::ExperimentalSvfSelection selection) noexcept;
    void setExperimentalSvfEnabled(bool enabled) noexcept
    {
        editFilterSelection([enabled](auto& s) { s.enabled = enabled; });
    }
    void setExperimentalSvfControl2(swaraxt::ShruthiSvfSection2Control control) noexcept
    {
        editFilterSelection([control](auto& s) { s.control2 = control; });
    }
    void setExperimentalSvfCutoff2(int value) noexcept
    {
        editFilterSelection([value](auto& s) { s.cutoff2 = static_cast<std::uint8_t>(juce::jlimit(0, 127, value)); });
    }
    void setExperimentalSvfResonance2(int value) noexcept
    {
        editFilterSelection([value](auto& s) { s.resonance2 = static_cast<std::uint8_t>(juce::jlimit(0, 63, value)); });
    }
    void setExperimentalSvfMode1(swaraxt::ShruthiSvf2pMode mode) noexcept
    {
        editFilterSelection([mode](auto& s) { s.mode1 = mode; });
    }
    void setExperimentalSvfMode2(swaraxt::ShruthiSvf2pMode mode) noexcept
    {
        editFilterSelection([mode](auto& s) { s.mode2 = mode; });
    }
    void setExperimentalSvfRouting(swaraxt::ShruthiSvfDualRouting routing) noexcept
    {
        editFilterSelection([routing](auto& s) { s.routing = routing; });
    }
    swaraxt::FilterQuality filterQuality() const noexcept { return engine_.filterQuality(); }

    static constexpr int kStateVersion = 4;
    static constexpr const char* kStateRoot = "SWARAXT_STATE";

#if defined(SWARAXT_ENABLE_STATE_PUBLICATION_TESTS)
    enum class StatePublicationPoint {
        programPublicationLocked, restoreGateLocked, bulkPreimagePublished, userPresetFileReady,
        stateReadBeforeLock, writerContended, restoreBeforeTuningPublish,
        userPresetTemporaryChosen, userPresetTemporaryWritten, restorePrepared, restoreBeforeSequence
    };
    using StatePublicationHook = void (*)(void*, StatePublicationPoint);
    void setStatePublicationHook(StatePublicationHook hook, void* context) noexcept
    {
        statePublicationHook_ = hook;
        statePublicationHookContext_ = context;
    }
#endif

 private:
    template <typename Edit>
    void editFilterSelection(Edit edit) noexcept
    {
        const juce::ScopedLock publication(publicationLock_);
        if (stateWriterActive_)
            return;
        auto requested = experimentalSvfSelection();
        edit(requested);
        engine_.requestFilterSelection(requested);
    }

    bool loadFactoryPreset(int index);
    void applyFactoryPreset(int index);
    RestoreResult restoreState(juce::ValueTree tree, bool fromPreset,
                               const juce::String& presetName = {}, juce::String* error = nullptr);
    void publishRestoreNotification(uint64_t revision, RestoreResult result) noexcept;
    void beginBulkPublication();
    void endBulkPublication() noexcept;
    void writeStateInformation(juce::MemoryBlock& destData);

    struct PresetMetadata {
        int program = 0;
        juce::String userName;
    };
    PresetMetadata presetMetadata() const;

    // Non-audio writers acquire publication before the audio admission gate.
    // Synchronous callbacks may read/save the committed generation, but cannot
    // recursively start another writer transaction.
    struct StateWriterScope {
        explicit StateWriterScope(SwaraXtAudioProcessor& processor);
        ~StateWriterScope();
        explicit operator bool() const noexcept { return acquired_; }
        StateWriterScope(const StateWriterScope&) = delete;
        StateWriterScope& operator=(const StateWriterScope&) = delete;
        SwaraXtAudioProcessor& processor_;
        juce::ScopedLock publication_;
        bool acquired_ = false;
    };

    struct BulkPublicationScope {
        explicit BulkPublicationScope(SwaraXtAudioProcessor& processor)
            : processor_(processor)
        {
            processor_.beginBulkPublication();
        }
        ~BulkPublicationScope() { processor_.endBulkPublication(); }
        BulkPublicationScope(const BulkPublicationScope&) = delete;
        BulkPublicationScope& operator=(const BulkPublicationScope&) = delete;
        SwaraXtAudioProcessor& processor_;
    };
    swaraxt::HostTransportSnapshot captureHostTransport() noexcept;
    static bool validatePresetName(const juce::String& name, juce::String& cleanName);
    bool decodePresetData(const void* data, int sizeInBytes, juce::ValueTree& state) const;
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    juce::AudioProcessorValueTreeState apvts_;
    swaraxt::ParameterCache parameterCache_;
    swaraxt::SequenceState sequenceState_;
    swaraxt::SwaraXtEngine engine_;
    const juce::File qualityPreferences_;
    int currentProgram_ = 0;
    std::atomic_flag stateUpdateGate_ = ATOMIC_FLAG_INIT;
    // The pre-transaction blob and metadata are installed before activation.
    // Active-transaction readers use that preimage for state serialization.
    std::atomic<bool> bulkPublicationActive_ { false };
    // Covers preset metadata and direct state serialization. Recursive so a
    // save that re-enters from a parameter listener can return the committed
    // snapshot. Not taken by the audio callback.
    juce::CriticalSection publicationLock_;
    juce::CriticalSection committedStateLock_;
    juce::MemoryBlock committedState_;
    PresetMetadata committedMetadata_;
    bool stateWriterActive_ = false;       // protected by publicationLock_
    // Advances for bulk/metadata changes and new save requests, not lock scopes
    // or stale file completions, which must not invalidate a newer save ticket.
    uint64_t stateWriterGeneration_ = 0;   // protected by publicationLock_
    std::atomic<bool> requestEngineReset_ { false };
    // Diagnostic only: the last completed restore outcome is not state authority.
    std::atomic<RestoreResult> lastRestoreResult_ { RestoreResult::success };
    // Each host request has an identity, including requests nested in listeners.
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static constexpr uint64_t kRestoreRevisionMask = (uint64_t { 1 } << 56) - 1;
    std::atomic<uint64_t> restoreRequestRevision_ { 0 };
    std::atomic<uint64_t> restoreNotification_ { 0 };
    std::atomic<bool> sequenceLocked_ { false };
    std::atomic<unsigned> randomNoteRange_ { 36u | (12u << 8) };
    bool isPrepared_ = false;
    bool engineInitialized_ = false;
    // Host program callbacks cannot distinguish selection from reassertion.
    // An explicit preset load replaces the restored session and clears this guard.
    std::atomic<bool> hostSessionStateRestored_ { false };
    double lastValidHostBpm_ = 120.0;
    juce::String currentUserPresetName_;
    juce::File presetDirectoryOverride_;

#if defined(SWARAXT_ENABLE_STATE_PUBLICATION_TESTS)
    void statePublicationPoint(StatePublicationPoint point)
    {
        if (statePublicationHook_ != nullptr)
            statePublicationHook_(statePublicationHookContext_, point);
    }
    StatePublicationHook statePublicationHook_ = nullptr;
    void* statePublicationHookContext_ = nullptr;
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SwaraXtAudioProcessor)
};
