// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>
#include <memory>
#include <vector>
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
#include "Engine/Filter/ShruthiSvf2p.h"

class SwaraXtAudioProcessor;
#endif

namespace swaraxt::ui {
class SwaraXtKnob;

class SvfSegments final : public juce::Component {
 public:
    enum class Style { separate, joined, compact };
    SvfSegments(const juce::String& name, const juce::StringArray& choices, Style style = Style::separate);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void setOptionHelp(int index, const juce::String& text);
    void setSelectedIndex(int index);
    int selectedIndex() const noexcept;
    std::function<void(int)> onSelect;
    juce::TextButton& option(int index) { return *buttons_[static_cast<size_t>(index)]; }
    juce::TextButton& buttonForTests(int index) { return option(index); }

 private:
    const Style style_;
    std::vector<std::unique_ptr<juce::TextButton>> buttons_;
};

#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
class DualSvfPanel final : public juce::Component {
 public:
    explicit DualSvfPanel(SwaraXtAudioProcessor& processor);
    ~DualSvfPanel() override;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void sync(const ExperimentalSvfSelection& requested);
    std::function<void()> closeRequested;
    std::function<void()> selectionChanged;

    SvfSegments& routingForTests() noexcept { return routing_; }
    SvfSegments& mode1ForTests() noexcept { return mode1_; }
    SvfSegments& mode2ForTests() noexcept { return mode2_; }
    SvfSegments& control2ForTests() noexcept { return control2_; }
    juce::Slider& cutoff2ForTests() noexcept;
    juce::Slider& resonance2ForTests() noexcept;
    juce::TextButton& closeForTests() noexcept { return close_; }
    juce::String requestedTextForTests() const { return requested_.getText(); }
    juce::String section2TextForTests() const { return section2Note_.getText(); }

 private:
    void published();
    SwaraXtAudioProcessor& processor_;
    juce::Label requested_, path_, filter1Title_, filter2Title_, control2Title_;
    juce::Label section2Note_;
    juce::TextButton close_ { "CLOSE" };
    SvfSegments routing_ { "Filter path", { "SECTION 1", "SERIAL", "PARALLEL" }, SvfSegments::Style::joined };
    SvfSegments mode1_ { "Filter 1 mode", { "LP", "BP", "HP" }, SvfSegments::Style::joined };
    SvfSegments mode2_ { "Filter 2 mode", { "LP", "BP", "HP" }, SvfSegments::Style::joined };
    SvfSegments control2_ { "Filter 2 control", { "FOLLOW", "INDEPENDENT", "RELATIVE" }, SvfSegments::Style::joined };
    std::unique_ptr<SwaraXtKnob> cutoff2_, resonance2_;
};
#endif

}  // namespace swaraxt::ui
