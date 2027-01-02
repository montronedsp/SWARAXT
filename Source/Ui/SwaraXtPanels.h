// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>

#include <functional>
#include <memory>
#include <vector>

#include "Ui/SwaraXtUiPalette.h"
#include "Ui/SwaraXtModulationNames.h"
#include "Ui/SwaraXtSegmentedControl.h"
#include "Ui/SwaraXtPanelWidgets.h"
#include "Ui/SwaraXtOscillatorPanel.h"
#include "Ui/SwaraXtModPanel.h"
#include "Ui/SwaraXtSeqPanel.h"
#include "Engine/SequenceState.h"

class SwaraXtAudioProcessor;

namespace swaraxt::ui {

class BoardPanel;

class MainPanel : public juce::Component {
 public:
    MainPanel();
    ~MainPanel() override;
    void attach(SwaraXtAudioProcessor& processor);
    void setSkinAssets(const SkinAssetCache& assets);
    void lookAndFeelChanged() override;
    void reflow();
    void setLocalViews(bool modulation, bool sequencer);
    void setBoardEditorView(bool visible);
    void refreshFilterQuality();
    SeqPanel& sequencerForTests() noexcept { return *sequencerView_; }
    SegmentedControl& synthesisForTests() noexcept { return synthesis_; }
    juce::TextButton& synthesisButtonForTests() noexcept { return synthesis_.option(1); }
    SegmentedControl& voiceForTests() noexcept { return voice_; }
    SegmentedControl& inputTuningForTests() noexcept { return inputTuning_; }
    SegmentedControl& filterQualityForTests() noexcept { return filterQuality_; }
    SegmentedControl& filterUltraForTests() noexcept { return filterUltra_; }
    juce::Label& filterQualityLabelForTests() noexcept { return filterQualityLabel_; }
    juce::ComboBox& legatoComboForTests() noexcept { return selectors_[static_cast<size_t>(kLegato)]->combo(); }
    juce::ComboBox& inputTuneBoxForTests() noexcept { return selectors_[static_cast<size_t>(kInputTune)]->combo(); }
    bool showingSequencer() const noexcept { return showingSequencer_; }
    int mixerTop() const noexcept { return mixModule_.getY(); }
    std::function<void()> workspaceChanged;
    BoardPanel& boardPanelForTests() noexcept { return *boardView_; }
    SwaraXtKnob& mixerOutForTests() noexcept { return *knobs_[kMixOut]; }
    void setSequencerHostSyncForTests(bool enabled);
    void setSequencerPatternForTests(int pattern);
    int sequencerPatternForTests() const;
    void setSequenceLayoutForTests(int length, int rotation, int groove);
    void setSequenceStepForTests(int step, int note, int event, int velocity, int value);
    const OscillatorPanel& oscillatorForTests(int index) const noexcept
    {
        return index == 0 ? osc1_ : osc2_;
    }
    OscillatorPanel& oscillatorForTests(int index) noexcept
    {
        return index == 0 ? osc1_ : osc2_;
    }
    SwaraXtKnob& filterKeyTrackForTests() noexcept
    {
        return *knobs_[static_cast<size_t>(kFilterKey)];
    }
    // Envelope knobs in constructor order: Env1 A/D/S/R then Env2 A/D/S/R (0..7).
    SwaraXtKnob& envelopeKnobForTests(int index) noexcept
    {
        return *knobs_[static_cast<size_t>(kEnv1Attack + index)];
    }
    juce::ComboBox& lfoRetrigComboForTests(int index) noexcept
    {
        const int selector = index == 0 ? kLfo1Retrig : kLfo2Retrig;
        return selectors_[static_cast<size_t>(selector)]->combo();
    }
    juce::ComboBox& lfoSyncComboForTests(int index) noexcept
    {
        const int selector = index == 0 ? kLfo1Sync : kLfo2Sync;
        return selectors_[static_cast<size_t>(selector)]->combo();
    }
    juce::ComboBox& lfoDivisionComboForTests(int index) noexcept
    {
        const int selector = index == 0 ? kLfo1Division : kLfo2Division;
        return selectors_[static_cast<size_t>(selector)]->combo();
    }
    SwaraXtKnob& lfoRateKnobForTests(int index) noexcept
    {
        const int knob = index == 0 ? kLfo1Rate : kLfo2Rate;
        return *knobs_[static_cast<size_t>(knob)];
    }
    SwaraXtKnob& lfoAttackKnobForTests(int index) noexcept
    {
        const int knob = index == 0 ? kLfo1Attack : kLfo2Attack;
        return *knobs_[static_cast<size_t>(knob)];
    }
    const SwaraXtKnob& filterKeyTrackForTests() const noexcept
    {
        return *knobs_[static_cast<size_t>(kFilterKey)];
    }
    ModPanel& modulationForTests() noexcept { return *modulationView_; }
    const ModPanel& modulationForTests() const noexcept { return *modulationView_; }
    juce::ComboBox& lfoWaveComboForTests(int index) noexcept
    {
        const int selector = index == 0 ? kLfo1Wave : kLfo2Wave;
        return selectors_[static_cast<size_t>(selector)]->combo();
    }
    juce::ComboBox& mixOperatorComboForTests() noexcept
    {
        return selectors_[static_cast<size_t>(kMixOperator)]->combo();
    }
    juce::ComboBox& subShapeComboForTests() noexcept
    {
        return selectors_[static_cast<size_t>(kSubShape)]->combo();
    }
    juce::ComboBox& sequenceEventComboForTests() noexcept;
    juce::ComboBox& arpComboForTests(int index) noexcept;
    bool modMatrixHeaderVisibleForTests() const noexcept
    {
        return mixModule_.secondaryHeaderVisibleForTests();
    }
    juce::Rectangle<int> sequenceStartBoundsForTests() const;
    juce::Rectangle<int> sequenceLengthBoundsForTests() const;
    juce::Rectangle<int> sequenceEventComboBoundsForTests() const;
    juce::Rectangle<int> sequenceNoteBoundsForTests() const;
    juce::Rectangle<int> sequenceVelocityBoundsForTests() const;
    juce::Rectangle<int> sequenceNavigationBoundsForTests() const;
    juce::Rectangle<int> arpComboBoundsForTests(int index) const;

 private:
    enum KnobIndex {
        kMixBalance,
        kMixSub,
        kMixNoise,
        kMixOut,
        kFilterCutoff,
        kFilterResonance,
        kFilterEnv,
        kFilterKey,
        kFilterLfo,
        kEnv1Attack,
        kEnv1Decay,
        kEnv1Sustain,
        kEnv1Release,
        kEnv2Attack,
        kEnv2Decay,
        kEnv2Sustain,
        kEnv2Release,
        kLfo1Rate,
        kLfo1Attack,
        kLfo2Rate,
        kLfo2Attack,
        kGlide,
        kMaster
    };

    enum SelectorIndex {
        kMixOperator,
        kSubShape,
        kLfo1Wave,
        kLfo1Retrig,
        kLfo1Sync,
        kLfo1Division,
        kLfo2Wave,
        kLfo2Retrig,
        kLfo2Sync,
        kLfo2Division,
        kLegato,
        kInputTune
    };

    SwaraXtModulePanel sourceModule_ { "" };
    SwaraXtModulePanel mixModule_ { "MIXER", "MOD MATRIX", 180 };
    SwaraXtModulePanel filterModule_ { "FILTER" };
    SwaraXtModulePanel envModule_ { "ENV 1 / VCF", "ENV 2 / VCA", 120 };
    SwaraXtModulePanel lfoModule_ { "LFO 1", "LFO 2", 120 };
    SwaraXtModulePanel perfModule_ { "GLOBAL" };

    OscillatorPanel osc1_ { "OSC 1", false };
    OscillatorPanel osc2_ { "OSC 2", true };

    EnvelopeTrace env1Trace_;
    EnvelopeTrace env2Trace_;
    LfoTrace lfo1Trace_;
    LfoTrace lfo2Trace_;
    juce::TextButton seqViewButton_ { "SEQ/ARP" };
    juce::TextButton boardViewButton_ { "FX" };
    SegmentedControl voice_ { "Voice", { "RETRIG", "LEGATO" } };
    SegmentedControl inputTuning_ { "Input tuning", { "OFF", "TUNED", "QUANT" } };
    juce::Label synthesisLabel_;
    SegmentedControl synthesis_ { "Synthesis engine", { "ORIG", "HD" } };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> synthesisAttachment_;
    juce::Label filterQualityLabel_;
    SegmentedControl filterQuality_ { "Classic filter quality", { "ECO", "NORMAL", "HIGH" } };
    juce::Label filterUltraLabel_;
    SegmentedControl filterUltra_ { "Ultra experimental filter", { "OFF", "ON" } };
    SwaraXtAudioProcessor* processor_ = nullptr;
    std::unique_ptr<ModPanel> modulationView_;
    std::unique_ptr<SeqPanel> sequencerView_;
    std::unique_ptr<BoardPanel> boardView_;

    std::vector<std::unique_ptr<SwaraXtKnob>> knobs_;
    std::vector<std::unique_ptr<SwaraXtSelector>> selectors_;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments_;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> selectorAttachments_;
    bool attached_ = false;
    bool showingModulation_ = false;
    bool showingSequencer_ = false;
    bool showingBoard_ = false;
};

}  // namespace swaraxt::ui
