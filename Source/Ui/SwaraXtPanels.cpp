// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtPanels.h"
#include "Ui/SwaraXtTypography.h"
#include "Ui/SwaraXtBoardPanel.h"
#include "Ui/SwaraXtModPanel.h"
#include "Ui/SwaraXtSeqPanel.h"

#include "Plugin/SwaraXtParameterLayout.h"
#include "Plugin/PluginProcessor.h"

namespace swaraxt::ui {

namespace {
constexpr std::array<FilterQuality, 3> filterQualities {
    FilterQuality::eco, FilterQuality::normal, FilterQuality::high
};
}

MainPanel::MainPanel()
{
    modulationView_ = std::make_unique<ModPanel>();
    sequencerView_ = std::make_unique<SeqPanel>();
    boardView_ = std::make_unique<BoardPanel>();
    addAndMakeVisible(sourceModule_);
    addAndMakeVisible(mixModule_);
    addAndMakeVisible(filterModule_);
    addAndMakeVisible(envModule_);
    addAndMakeVisible(lfoModule_);
    addAndMakeVisible(perfModule_);

    auto addKnob = [this](const char* label, KnobSize size = KnobSize::standard) {
        knobs_.push_back(std::make_unique<SwaraXtKnob>(label, size));
    };
    addKnob("BALANCE");
    addKnob("SUB");
    addKnob("NOISE");
    addKnob("MIXER OUT");
    addKnob("CUTOFF", KnobSize::large);
    addKnob("RES", KnobSize::large);
    addKnob("ENV");
    addKnob("KEY TRACK");
    addKnob("LFO");
    addKnob("A");
    addKnob("D");
    addKnob("S");
    addKnob("R");
    addKnob("A");
    addKnob("D");
    addKnob("S");
    addKnob("R");
    addKnob("RATE");
    addKnob("FADE");
    addKnob("RATE");
    addKnob("FADE");
    addKnob("GLIDE");
    addKnob("MASTER");

    auto addSelector = [this](const char* label, const juce::StringArray& items, bool primary = false) {
        selectors_.push_back(std::make_unique<SwaraXtSelector>(label, items, primary));
    };
    addSelector("OPERATOR", operatorNames(), true);
    addSelector("SHAPE", subShapeNames());
    addSelector("WAVEFORM", lfoWaveformNames());
    addSelector("RETRIGGER", lfoModeNames());
    addSelector("TIMING", timingModeNames());
    addSelector("DIVISION", beatDivisionNames());
    addSelector("WAVEFORM", lfoWaveformNames());
    addSelector("RETRIGGER", lfoModeNames());
    addSelector("TIMING", timingModeNames());
    addSelector("DIVISION", beatDivisionNames());
    selectors_[kLfo1Wave]->combo().setTitle("LFO 1 waveform");
    selectors_[kLfo2Wave]->combo().setTitle("LFO 2 waveform");
    addSelector("VOICE", legatoNames());
    addSelector("INPUT TUNE", juce::StringArray { "OFF", "TUNED", "QUANTIZED" });
    voice_.setOptionHelp(0, "Retrigger");
    inputTuning_.setOptionHelp(0, "Off: original MIDI keyboard tuning.");
    inputTuning_.setOptionHelp(1, "Tuned: incoming MIDI notes follow the active SWT1 keyboard mapping.");
    inputTuning_.setOptionHelp(2, "Quantized: incoming MIDI notes snap to the nearest pitch of the active tuning.");

    sourceModule_.body().addAndMakeVisible(osc1_);
    sourceModule_.body().addAndMakeVisible(osc2_);

    for (int i = kMixBalance; i <= kMixOut; ++i)
        mixModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(i)]);
    mixModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(kMixOperator)]);
    mixModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(kSubShape)]);
    mixModule_.body().addChildComponent(*modulationView_);

    for (int i = kFilterCutoff; i <= kFilterLfo; ++i)
        filterModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(i)]);
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    filterModule_.body().addAndMakeVisible(filterModel_);
    filterModule_.body().addAndMakeVisible(dualSvfViewButton_);
    dualSvfViewButton_.getProperties().set("swaraxtCompactAction", true);
    dualSvfViewButton_.setTooltip("Show or hide Dual SVF routing, modes and Filter 2 controls");
    dualSvfViewButton_.onClick = [this] {
        if (dualSvfView_) setDualSvfView(! dualSvfView_->isVisible());
    };
    filterModel_.setOptionHelp(0, "Select the Classic IR3109 filter");
    filterModel_.setOptionHelp(1, "Select the Dual SVF filter");
#else
    auto& filterBody = filterModule_.body();
    classicFilterLabel_.setComponentID("classic-filter-identity");
    legacyFilterLabel_.setComponentID("legacy-filter-selection");
    convertLegacyFilter_.setComponentID("convert-legacy-filter");
    classicFilterLabel_.setText("CLASSIC IR3109", juce::dontSendNotification);
    legacyFilterLabel_.setText("LEGACY DUAL SVF", juce::dontSendNotification);
    legacyFilterLabel_.setTitle("Saved filter selection: legacy Dual SVF");
    legacyFilterLabel_.setTooltip("The saved Dual SVF setup is retained. The engine applies filter changes at an audio boundary.");
    for (auto* label : { &classicFilterLabel_, &legacyFilterLabel_ })
    {
        setTextRole(*label, TextRole::parameterLabel);
        label->setJustificationType(juce::Justification::centred);
    }
    filterBody.addAndMakeVisible(classicFilterLabel_);
    filterBody.addChildComponent(legacyFilterLabel_);
    filterBody.addChildComponent(convertLegacyFilter_);
    convertLegacyFilter_.getProperties().set("swaraxtCompactAction", true);
    convertLegacyFilter_.setTitle("Convert the current patch to Classic IR3109");
    convertLegacyFilter_.setTooltip("Switch this patch to Classic IR3109. Reload the original preset or project to recover Dual SVF.");
    convertLegacyFilter_.setWantsKeyboardFocus(true);
    convertLegacyFilter_.onClick = [this] {
        processor_->setExperimentalSvfEnabled(false);
        refreshExperimentalSvf();
    };
#endif
    filterModule_.setName("Filter");
    auto& global = perfModule_.body();
    // Keep the existing ComboBoxAttachments as the sole parameter bindings.
    // The inline buttons share their choice order and never write directly to the host.
    const auto inlineChoices = [&global](SwaraXtSelector& selector, SvfSegments& choices)
    {
        auto& box = selector.combo();
        box.setVisible(false);
        global.addAndMakeVisible(choices);
        choices.onSelect = [&box](int index) { box.setSelectedItemIndex(index, juce::sendNotificationSync); };
        box.onChange = [&box, &choices] { choices.setSelectedIndex(box.getSelectedItemIndex()); };
    };
    inlineChoices(*selectors_[kLegato], voice_);
    inlineChoices(*selectors_[kInputTune], inputTuning_);
    global.addAndMakeVisible(synthesisLabel_);
    global.addAndMakeVisible(synthesis_);
    global.addAndMakeVisible(filterQualityLabel_);
    global.addAndMakeVisible(filterQuality_);
    for (auto* label : { &synthesisLabel_, &filterQualityLabel_ })
    {
        setTextRole(*label, TextRole::parameterLabel);
        label->setJustificationType(juce::Justification::centredLeft);
    }
    synthesisLabel_.setText("ENGINE", juce::dontSendNotification);
    synthesis_.setOptionHelp(0, "Original synthesis");
    synthesis_.setOptionHelp(1, "HD synthesis");
    synthesis_.option(1).setComponentID(IDs::synthesisHd);
    synthesis_.setSelectedIndex(0);
    // The host attaches only to HD. Selecting Original turns HD off via the radio group.
    synthesis_.option(1).onStateChange = [this] {
        synthesis_.option(0).setToggleState(! synthesis_.option(1).getToggleState(), juce::dontSendNotification);
    };
    filterQualityLabel_.setTitle("Classic filter quality");
    filterQualityLabel_.setTooltip("Processing quality used by Classic IR3109");
    perfModule_.addAndMakeVisible(boardViewButton_);
    boardViewButton_.getProperties().set("swaraxtCompactAction", true);
    boardViewButton_.setTooltip("Effects after the selected filter");
    perfModule_.body().addChildComponent(*boardView_);
    boardViewButton_.onClick = [this] { setBoardEditorView(!showingBoard_); };

    envModule_.body().addAndMakeVisible(env1Trace_);
    envModule_.body().addAndMakeVisible(env2Trace_);
    for (int i = kEnv1Attack; i <= kEnv2Release; ++i)
        envModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(i)]);

    lfoModule_.body().addAndMakeVisible(lfo1Trace_);
    lfoModule_.body().addAndMakeVisible(lfo2Trace_);
    for (int i = kLfo1Rate; i <= kLfo2Attack; ++i)
        lfoModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(i)]);
    for (int i = kLfo1Wave; i <= kLfo2Retrig; ++i)
        lfoModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(i)]);
    for (int i : { kLfo2Sync, kLfo2Division })
        lfoModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(i)]);
    mixModule_.addAndMakeVisible(seqViewButton_);
    seqViewButton_.getProperties().set("swaraxtSecondaryAction", true);
    mixModule_.body().addChildComponent(*sequencerView_);

    perfModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(kGlide)]);
    perfModule_.body().addAndMakeVisible(*knobs_[static_cast<size_t>(kMaster)]);
    perfModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(kLegato)]);
    perfModule_.body().addAndMakeVisible(*selectors_[static_cast<size_t>(kInputTune)]);

    seqViewButton_.onClick = [this] { setLocalViews(false, ! showingSequencer_); };
    lookAndFeelChanged();
    setLocalViews(false, false);
}

MainPanel::~MainPanel() = default;

void MainPanel::attach(SwaraXtAudioProcessor& processor)
{
    if (attached_)
        return;

    processor_ = &processor;
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    dualSvfView_ = std::make_unique<DualSvfPanel>(processor);
    addChildComponent(*dualSvfView_);
    dualSvfView_->closeRequested = [this] { setDualSvfView(false); };
    dualSvfView_->selectionChanged = [this] { refreshExperimentalSvf(); };
    filterModel_.onSelect = [this](int index) {
        const bool dual = index == 1;
        if (processor_->experimentalSvfSelection().enabled != dual)
            processor_->setExperimentalSvfEnabled(dual);
        refreshExperimentalSvf();
    };
#endif
    filterQuality_.onSelect = [this](int index) {
        processor_->selectFilterQuality(filterQualities[static_cast<std::size_t>(index)]);
        refreshExperimentalSvf();
    };
    refreshExperimentalSvf();
    auto& apvts = processor.getApvts();
    synthesisAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, IDs::synthesisHd, synthesis_.option(1));
    const char* knobIds[] = {
        swaraxt::IDs::mixBalance, swaraxt::IDs::mixSub, swaraxt::IDs::mixNoise, swaraxt::IDs::postMixer,
        swaraxt::IDs::filterCutoff, swaraxt::IDs::filterResonance, swaraxt::IDs::filterEnvDepth,
        swaraxt::IDs::filterKeyTracking, swaraxt::IDs::filterLfoDepth,
        swaraxt::IDs::env1Attack, swaraxt::IDs::env1Decay, swaraxt::IDs::env1Sustain, swaraxt::IDs::env1Release,
        swaraxt::IDs::env2Attack, swaraxt::IDs::env2Decay, swaraxt::IDs::env2Sustain, swaraxt::IDs::env2Release,
        swaraxt::IDs::lfo1Rate, swaraxt::IDs::lfo1Attack,
        swaraxt::IDs::lfo2Rate, swaraxt::IDs::lfo2Attack,
        swaraxt::IDs::perfGlide, swaraxt::IDs::master
    };

    sliderAttachments_.clear();
    sliderAttachments_.reserve(knobs_.size());
    for (size_t i = 0; i < knobs_.size(); ++i)
    {
        if (i == kFilterEnv) knobs_[i]->slider().setTooltip("ENV 1 -> Filter Cutoff");
        if (i == kFilterLfo) knobs_[i]->slider().setTooltip("LFO 2 -> Filter Cutoff");
        setSliderDefault(apvts, knobIds[i], knobs_[i]->slider());
        sliderAttachments_.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            apvts, knobIds[i], knobs_[i]->slider()));
        if (i != kMixOut && dynamic_cast<juce::AudioParameterFloat*>(apvts.getParameter(knobIds[i])) != nullptr) {
            auto& slider = knobs_[i]->slider();
            const bool frequency = juce::String(knobIds[i]) == swaraxt::IDs::filterCutoff;
            slider.textFromValueFunction = [frequency](double value) {
                if (!frequency)
                    return juce::String(value, 3);
                if (value < 100.0)
                    return juce::String(value, 1) + " Hz";
                if (value < 1000.0)
                    return juce::String(juce::roundToInt(value)) + " Hz";
                return juce::String(value / 1000.0, value < 10000.0 ? 2 : 1) + " kHz";
            };
            slider.updateText();
        }
    }

    const char* selectorIds[] = {
        swaraxt::IDs::osc1Option,
        swaraxt::IDs::mixSubShape,
        swaraxt::IDs::lfo1Wave, swaraxt::IDs::lfo1Retrig,
        swaraxt::IDs::lfo1Sync, swaraxt::IDs::lfo1Division,
        swaraxt::IDs::lfo2Wave, swaraxt::IDs::lfo2Retrig,
        swaraxt::IDs::lfo2Sync, swaraxt::IDs::lfo2Division,
        swaraxt::IDs::perfLegato,
        swaraxt::IDs::midiInputTuning
    };

    auto& mixerOut = knobs_[kMixOut]->slider();
    mixerOut.setComponentID(IDs::postMixer);
    mixerOut.setName("Mixer Out");
    mixerOut.setTitle("Mixer Out");
    mixerOut.setTooltip("Mixer output gain before the filter");

    selectorAttachments_.clear();
    selectorAttachments_.reserve(selectors_.size());
    for (size_t i = 0; i < selectors_.size(); ++i)
        selectorAttachments_.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, selectorIds[i], selectors_[i]->combo()));

    osc1_.attach(apvts, swaraxt::IDs::osc1Shape, swaraxt::IDs::osc1Range,
                 swaraxt::IDs::osc1Param);
    osc2_.attach(apvts, swaraxt::IDs::osc2Shape, swaraxt::IDs::osc2Range,
                 swaraxt::IDs::osc2Param, swaraxt::IDs::osc2Option);

    env1Trace_.bind(apvts, swaraxt::IDs::env1Attack, swaraxt::IDs::env1Decay,
                    swaraxt::IDs::env1Sustain, swaraxt::IDs::env1Release);
    env2Trace_.bind(apvts, swaraxt::IDs::env2Attack, swaraxt::IDs::env2Decay,
                    swaraxt::IDs::env2Sustain, swaraxt::IDs::env2Release);
    lfo1Trace_.bind(apvts, swaraxt::IDs::lfo1Wave, swaraxt::IDs::lfo1Rate);
    lfo2Trace_.bind(apvts, swaraxt::IDs::lfo2Wave, swaraxt::IDs::lfo2Rate);
    modulationView_->attach(processor);
    sequencerView_->attach(processor);
    boardView_->attach(apvts);
    attached_ = true;
}

void MainPanel::setSkinAssets(const SkinAssetCache& assets)
{
    const auto* frame = assets.get(AssetRole::visualizerFrame);
    lfo1Trace_.setFrame(frame);
    lfo2Trace_.setFrame(frame);
    env1Trace_.setFrame(frame);
    env2Trace_.setFrame(frame);
}

void MainPanel::lookAndFeelChanged()
{
    synthesisLabel_.setColour(juce::Label::textColourId, Palette::mutedText());
    filterQualityLabel_.setColour(juce::Label::textColourId, Palette::mutedText());
    seqViewButton_.setColour(juce::TextButton::textColourOffId,
                             Palette::skin().secondaryText);
    seqViewButton_.setColour(juce::TextButton::textColourOnId,
                             Palette::skin().primaryText);
    const auto setActionColours = [](juce::TextButton& button) {
        button.setColour(juce::TextButton::textColourOffId, Palette::skin().primaryText.withAlpha(0.84f));
        button.setColour(juce::TextButton::textColourOnId, Palette::skin().primaryText);
    };
    setActionColours(boardViewButton_);
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    setActionColours(dualSvfViewButton_);
#else
    setActionColours(convertLegacyFilter_);
    classicFilterLabel_.setColour(juce::Label::textColourId, Palette::mutedText());
    legacyFilterLabel_.setColour(juce::Label::textColourId, Palette::mutedText());
#endif
}

void MainPanel::refreshExperimentalSvf()
{
    if (processor_ == nullptr) return;
    const auto requested = processor_->experimentalSvfSelection();
    const auto quality = std::find(filterQualities.begin(), filterQualities.end(), processor_->filterQuality());
    filterQuality_.setSelectedIndex(static_cast<int>(quality - filterQualities.begin()));
    filterQualityLabel_.setText(requested.enabled ? "CLASSIC QUALITY" : "QUALITY", juce::dontSendNotification);
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    // A restore can decline a click. Always reflect the processor's accepted model.
    filterModel_.setSelectedIndex(requested.enabled ? 1 : 0);
    const auto packed = ExperimentalSvfSelection::pack(requested);
    if (displayedSvfSelection_ == packed) return;
    displayedSvfSelection_ = packed;
    dualSvfView_->sync(requested);
#else
    // The footer describes the accepted patch selection. Bank adoption is
    // performed separately by the audio engine at its existing switch point.
    if (!requested.enabled && convertLegacyFilter_.hasKeyboardFocus(false))
        knobs_[kFilterCutoff]->slider().grabKeyboardFocus();
    classicFilterLabel_.setVisible(!requested.enabled);
    legacyFilterLabel_.setVisible(requested.enabled);
    convertLegacyFilter_.setVisible(requested.enabled);
#endif
}

#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
void MainPanel::setDualSvfView(bool visible)
{
    if (! dualSvfView_) return;
    refreshExperimentalSvf();
    dualSvfView_->setVisible(visible);
    // Covered modules must also leave keyboard focus traversal while expanded.
    perfModule_.setVisible(! visible);
    envModule_.setVisible(! visible);
    dualSvfViewButton_.setToggleState(visible, juce::dontSendNotification);
    if (visible) dualSvfView_->toFront(false);
    else if (dualSvfViewButton_.isShowing()) dualSvfViewButton_.grabKeyboardFocus();
}

#endif

void MainPanel::setBoardEditorView(bool visible)
{
    showingBoard_ = visible;
    perfModule_.setTitle(visible ? "FX" : "GLOBAL");
    boardViewButton_.setButtonText(visible ? "GLOBAL" : "FX");
    boardViewButton_.setTooltip(visible ? "Return to Global controls" : "Effects after the Classic filter");
    reflow();
}

void MainPanel::setLocalViews(bool modulation, bool sequencer)
{
    showingModulation_ = modulation;
    showingSequencer_ = sequencer;
    modulationView_->setVisible(modulation);
    sequencerView_->setVisible(sequencer);
    seqViewButton_.setToggleState(sequencer, juce::dontSendNotification);
    seqViewButton_.setButtonText(sequencer ? "SYNTH" : "SEQ/ARP");
    mixModule_.setSecondaryHeaderVisible(! sequencer);
    mixModule_.setTitle(sequencer ? "SEQ / ARP" : "MIXER");
    seqViewButton_.toFront(false);
    reflow();
    if (workspaceChanged) workspaceChanged();
}

juce::ComboBox& MainPanel::sequenceEventComboForTests() noexcept
{
    return sequencerView_->eventComboForTests();
}

juce::ComboBox& MainPanel::arpComboForTests(int index) noexcept
{
    return sequencerView_->arpComboForTests(index);
}

juce::Rectangle<int> MainPanel::sequenceStartBoundsForTests() const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->startBoundsForTests());
}

juce::Rectangle<int> MainPanel::sequenceLengthBoundsForTests() const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->lengthBoundsForTests());
}

juce::Rectangle<int> MainPanel::sequenceEventComboBoundsForTests() const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->eventComboBoundsForTests());
}

juce::Rectangle<int> MainPanel::sequenceNoteBoundsForTests() const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->noteBoundsForTests());
}

juce::Rectangle<int> MainPanel::sequenceVelocityBoundsForTests() const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->velocityBoundsForTests());
}

juce::Rectangle<int> MainPanel::sequenceNavigationBoundsForTests() const
{
    return mixModule_.body().getLocalArea(&seqViewButton_, seqViewButton_.getLocalBounds());
}

juce::Rectangle<int> MainPanel::arpComboBoundsForTests(int index) const
{
    return mixModule_.body().getLocalArea(sequencerView_.get(),
                                          sequencerView_->arpComboBoundsForTests(index));
}

void MainPanel::setSequencerHostSyncForTests(bool enabled)
{
    sequencerView_->setHostSyncForTests(enabled);
}


void MainPanel::setSequencerPatternForTests(int pattern)
{
    sequencerView_->setArpPatternForTests(pattern);
}

int MainPanel::sequencerPatternForTests() const
{
    return sequencerView_->arpPatternForTests();
}

void MainPanel::setSequenceLayoutForTests(int length, int rotation, int groove)
{
    sequencerView_->setSequenceLayoutForTests(length, rotation, groove);
}

void MainPanel::setSequenceStepForTests(int step, int note, int event, int velocity, int value)
{
    sequencerView_->setSequenceStepForTests(step, note, event, velocity, value);
}

void MainPanel::reflow()
{
    // The outer columns share divider centres and the same lower display row.
    constexpr int top = 18, second = 144, modulation = 244, bottom = 509;
    constexpr int leftX = 26, rightX = 769, columnWidth = 318;
    const juce::Rectangle<int> oscillators { leftX, top, columnWidth, modulation - top - Layout::moduleInnerPad };
    sourceModule_.setBounds(oscillators.expanded(Layout::moduleInnerPad));
    auto source = sourceModule_.body().getLocalBounds();
    osc1_.setBounds(source.removeFromTop(second - top - Layout::moduleInnerPad));
    source.removeFromTop(Layout::moduleInnerPad);
    osc2_.setBounds(source);

    filterModule_.setBounds(rightX, top, columnWidth, second - top);
    perfModule_.setBounds(rightX, second, columnWidth, modulation - second);
    lfoModule_.setBounds(leftX, modulation, columnWidth, bottom - modulation);
    envModule_.setBounds(rightX, modulation, columnWidth, bottom - modulation);
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    if (dualSvfView_) dualSvfView_->setBounds(rightX, second, columnWidth, bottom - second - Layout::moduleInnerPad);
#endif
    mixModule_.setBounds(383, showingSequencer_ ? 105 : 184, 347, showingSequencer_ ? 398 : 323);

    auto mix = mixModule_.body().getLocalBounds();
    if (!showingSequencer_) mix.removeFromTop(8);
    constexpr int actionWidth = 58;
    constexpr int actionHeight = 18;
    constexpr int modMatrixTitleWidth = 100;
    constexpr int modMatrixDividerY = 180;
    const auto bodyBounds = mixModule_.body().getBounds();
    const int sequenceActionX = (mixModule_.getWidth() + modMatrixTitleWidth) / 2
        + 10 - bodyBounds.getX();
    const int sequenceActionY = modMatrixDividerY - bodyBounds.getY()
        - actionHeight / 2;
    seqViewButton_.setBounds(sequenceActionX + bodyBounds.getX(), showingSequencer_ ? 2 : sequenceActionY + bodyBounds.getY(),
                             actionWidth, actionHeight);
    mixModule_.setSecondaryActionBounds(
        showingSequencer_ ? juce::Rectangle<int>{} : seqViewButton_.getBounds());
    mixModule_.setPrimaryActionBounds(showingSequencer_ ? seqViewButton_.getBounds() : juce::Rectangle<int>{});
    sequencerView_->setBounds(mix);
    auto matrix = mix.removeFromBottom(149);
    matrix.removeFromTop(Layout::moduleHeaderRow);
    modulationView_->setBounds(matrix);
    modulationView_->reflow();
    sequencerView_->reflow();
    layoutRow(mix.removeFromTop(78),
               { knobs_[kMixBalance].get(), knobs_[kMixSub].get(), knobs_[kMixNoise].get(), knobs_[kMixOut].get() });
    mix.removeFromTop(6);
    layoutRow(mix, { selectors_[kMixOperator].get(), selectors_[kSubShape].get() }, 5);

    auto filter = filterModule_.body().getLocalBounds();
    constexpr int compactRowHeight = 16;
    auto footer = filter.removeFromBottom(compactRowHeight);
    filter.removeFromBottom(5);
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
    constexpr int modelWidth = 154;
    constexpr int setupWidth = 64;
    constexpr int setupGap = 6;
    auto modelRow = footer.withSizeKeepingCentre(modelWidth + setupGap + setupWidth, compactRowHeight);
    filterModel_.setBounds(modelRow.removeFromLeft(modelWidth));
    dualSvfViewButton_.setBounds(modelRow.removeFromRight(setupWidth));
#else
    classicFilterLabel_.setBounds(footer);
    footer = footer.withSizeKeepingCentre(224, compactRowHeight);
    legacyFilterLabel_.setBounds(footer.removeFromLeft(105));
    convertLegacyFilter_.setBounds(footer.removeFromRight(112));
#endif
    boardViewButton_.setBounds(203, 3, 47, compactRowHeight);
    perfModule_.setPrimaryActionBounds(boardViewButton_.getBounds());
    layoutRow(filter, { knobs_[kFilterCutoff].get(), knobs_[kFilterResonance].get(),
                        knobs_[kFilterEnv].get(), knobs_[kFilterKey].get(),
                        knobs_[kFilterLfo].get() }, 3);

    // Reserve the same clear band above both pairs of traces at every GUI scale.
    const auto layoutTraces = [](juce::Rectangle<int>& body, juce::Component& first, juce::Component& secondTrace)
    {
        auto row = body.removeFromBottom(38);
        body.removeFromBottom(9);
        first.setBounds(row.removeFromLeft((row.getWidth() - 8) / 2));
        row.removeFromLeft(8);
        secondTrace.setBounds(row);
    };
    constexpr int dividerSpace = 30;
    auto env = envModule_.body().getLocalBounds();
    layoutTraces(env, env1Trace_, env2Trace_);
    auto layoutEnv = [&](juce::Rectangle<int> bounds,
                         int a,
                         int d,
                         int s,
                         int r) {
        layoutRow(bounds, { knobs_[static_cast<size_t>(a)].get(),
                            knobs_[static_cast<size_t>(d)].get(),
                            knobs_[static_cast<size_t>(s)].get(),
                            knobs_[static_cast<size_t>(r)].get() }, 4);
    };
    layoutEnv(env.removeFromTop((env.getHeight() - dividerSpace) / 2),
              kEnv1Attack, kEnv1Decay, kEnv1Sustain, kEnv1Release);
    env.removeFromTop(dividerSpace);
    layoutEnv(env, kEnv2Attack, kEnv2Decay, kEnv2Sustain, kEnv2Release);

    auto lfo = lfoModule_.body().getLocalBounds();
    auto layoutLfo = [&](juce::Rectangle<int> bounds,
                         int wave,
                         int mode,
                         int rate,
                         int attack) {
        auto selectorArea = bounds.removeFromLeft(188);
        bounds.removeFromLeft(4);
        constexpr int rowHeight = Layout::selectorLabelHeight + 2 + Layout::selectorHeight;
        auto selectors = selectorArea.removeFromTop(rowHeight);
        layoutRow(selectors, { selectors_[static_cast<size_t>(wave)].get(),
                               selectors_[static_cast<size_t>(mode)].get() }, 4);
        auto timing = selectorArea.removeFromBottom(rowHeight);
        const int sync = mode == kLfo1Retrig ? kLfo1Sync : kLfo2Sync;
        const int division = mode == kLfo1Retrig ? kLfo1Division : kLfo2Division;
        layoutRow(timing, { selectors_[static_cast<size_t>(sync)].get(),
                            selectors_[static_cast<size_t>(division)].get() }, 4);
        layoutRow(bounds, { knobs_[static_cast<size_t>(rate)].get(),
                            knobs_[static_cast<size_t>(attack)].get() }, 4);
    };
    layoutTraces(lfo, lfo1Trace_, lfo2Trace_);
    auto lfo1 = lfo.removeFromTop((lfo.getHeight() - dividerSpace) / 2);
    lfo.removeFromTop(dividerSpace);
    layoutLfo(lfo1, kLfo1Wave, kLfo1Retrig, kLfo1Rate, kLfo1Attack);
    layoutLfo(lfo, kLfo2Wave, kLfo2Retrig, kLfo2Rate, kLfo2Attack);

    const bool showMix = ! showingModulation_ && ! showingSequencer_;
    juce::ignoreUnused(showMix);
    for (int i = kMixBalance; i <= kMixOut; ++i)
        knobs_[static_cast<size_t>(i)]->setVisible(! showingSequencer_);
    selectors_[kMixOperator]->setVisible(! showingSequencer_);
    selectors_[kSubShape]->setVisible(! showingSequencer_);
    modulationView_->setVisible(! showingSequencer_);
    sequencerView_->setVisible(showingSequencer_);

    lfo1Trace_.setVisible(true);
    lfo2Trace_.setVisible(true);
    for (int i = kLfo1Rate; i <= kLfo2Attack; ++i)
        knobs_[static_cast<size_t>(i)]->setVisible(true);
    for (int i = kLfo1Wave; i <= kLfo2Division; ++i)
        selectors_[static_cast<size_t>(i)]->setVisible(true);

    auto perf = perfModule_.body().getLocalBounds();
    boardView_->setBounds(perf);
    boardView_->setVisible(showingBoard_);
    knobs_[kMaster]->setVisible(!showingBoard_);
    knobs_[kGlide]->setVisible(!showingBoard_);
    selectors_[kLegato]->setVisible(!showingBoard_);
    selectors_[kInputTune]->setVisible(!showingBoard_);
    synthesisLabel_.setVisible(!showingBoard_);
    synthesis_.setVisible(!showingBoard_);
    filterQualityLabel_.setVisible(!showingBoard_);
    filterQuality_.setVisible(!showingBoard_);
    voice_.setVisible(!showingBoard_);
    inputTuning_.setVisible(!showingBoard_);

    layoutRow(perf.removeFromLeft(94), { knobs_[kMaster].get(), knobs_[kGlide].get() }, 4);
    perf.removeFromLeft(10);
    const auto row = [&perf](juce::Component& label, SvfSegments& choices)
    {
        auto line = perf.removeFromTop(compactRowHeight);
        perf.removeFromTop(1);
        auto labelBounds = line.removeFromLeft(92);
        label.setBounds(labelBounds.withSizeKeepingCentre(labelBounds.getWidth(), Layout::selectorLabelHeight));
        choices.setBounds(line);
    };
    row(*selectors_[kLegato], voice_);
    row(*selectors_[kInputTune], inputTuning_);
    row(synthesisLabel_, synthesis_);
    row(filterQualityLabel_, filterQuality_);
}

}  // namespace swaraxt::ui
