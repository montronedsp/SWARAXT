// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtDualSvfPanel.h"
#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
#include "Ui/SwaraXtPanels.h"
#include "Plugin/PluginProcessor.h"
#endif
#include "Ui/SwaraXtTypography.h"
#include "Ui/SwaraXtUiPalette.h"
#include <array>

namespace swaraxt::ui {

namespace {
class SegmentButton final : public juce::TextButton {
 public:
    SegmentButton(const juce::String& caption, SvfSegments::Style style)
        : juce::TextButton(caption), compact_(style == SvfSegments::Style::compact) {}
    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        if (compact_)
        {
            const auto ink = Palette::skin().primaryText;
            const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
            if (getToggleState() || over || down)
            {
                g.setColour(ink.withAlpha(down ? 0.17f : 0.09f));
                g.fillRoundedRectangle(bounds, 3.0f);
            }
            if (getToggleState())
            {
                g.setColour(Palette::accent());
                const auto indicator = bounds.reduced(7.0f, 0.0f);
                g.fillRect(indicator.getX(), indicator.getBottom() - 1.0f, indicator.getWidth(), 1.0f);
            }
            getLookAndFeel().drawButtonText(g, *this, over, down);
        }
        else if (isConnectedOnLeft() || isConnectedOnRight())
        {
            if (getToggleState() || over || down)
            {
                g.setColour(getToggleState() ? Palette::accent() : Palette::skin().hover.withAlpha(0.25f));
                g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), 3.0f);
            }
            getLookAndFeel().drawButtonText(g, *this, over, down);
        }
        else
            juce::TextButton::paintButton(g, over, down);
        if (hasKeyboardFocus(false))
        {
            g.setColour(Palette::skin().focus);
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.5f), 4.0f, 1.5f);
        }
    }

 private:
    const bool compact_;
};

#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
constexpr std::array<ShruthiSvf2pMode, 3> modes {
    ShruthiSvf2pMode::lowPass, ShruthiSvf2pMode::bandPass, ShruthiSvf2pMode::highPass
};
constexpr std::array<ShruthiSvfDualRouting, 3> routes {
    ShruthiSvfDualRouting::section1, ShruthiSvfDualRouting::serial, ShruthiSvfDualRouting::parallel
};
#endif
}

SvfSegments::SvfSegments(const juce::String& name, const juce::StringArray& choices, Style style)
    : style_(style)
{
    setName(name);
    for (int i = 0; i < choices.size(); ++i)
    {
        auto button = std::make_unique<SegmentButton>(choices[i], style_);
        button->setName(name + ": " + choices[i]);
        button->setTitle(button->getName());
        button->setTooltip(button->getName());
        button->setWantsKeyboardFocus(true);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(1);
        if (style_ == Style::joined)
            button->setConnectedEdges((i > 0 ? static_cast<int>(juce::Button::ConnectedOnLeft) : 0)
                                      | (i + 1 < choices.size() ? static_cast<int>(juce::Button::ConnectedOnRight) : 0));
        button->onClick = [this, i] {
            // JUCE also notifies the radio button that is being switched off.
            if (buttons_[static_cast<size_t>(i)]->getToggleState() && onSelect) onSelect(i);
        };
        addAndMakeVisible(*button);
        buttons_.push_back(std::move(button));
    }
    lookAndFeelChanged();
}

void SvfSegments::paint(juce::Graphics& g)
{
    if (style_ == Style::separate) return;
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    if (style_ == Style::joined)
    {
        g.setColour(Palette::skin().displayBackground);
        g.fillRoundedRectangle(bounds, 4.0f);
    }
    g.setColour(style_ == Style::compact
                    ? Palette::skin().primaryText.withAlpha(0.23f)
                    : Palette::skin().displayBorder);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
}

void SvfSegments::resized()
{
    const int count = static_cast<int>(buttons_.size());
    const bool joined = style_ != Style::separate;
    int left = 0;
    for (int i = 0; i < count; ++i)
    {
        int right = getWidth() * (i + 1) / count;
        // Align the three-way Global rows, with room for NORMAL in the middle.
        if (joined && count == 3 && i < 2)
            right = getWidth() * (i == 0 ? 30 : 68) / 100;
        const int gap = !joined && i + 1 < count ? 3 : 0;
        buttons_[static_cast<size_t>(i)]->setBounds(left, 0, right - left - gap, getHeight());
        left = right;
    }
}

void SvfSegments::lookAndFeelChanged()
{
    const bool joined = style_ == Style::joined;
    for (auto& button : buttons_)
    {
        const auto ink = Palette::skin().primaryText;
        const auto dimmed = style_ == Style::compact ? ink.withAlpha(0.76f) : ink;
        button->setColour(juce::TextButton::textColourOffId, joined ? Palette::skin().displayText : dimmed);
        button->setColour(juce::TextButton::textColourOnId, joined ? Palette::accent().contrasting() : ink);
    }
}

void SvfSegments::setOptionHelp(int index, const juce::String& text)
{
    option(index).setTitle(text);
    option(index).setTooltip(text);
}

void SvfSegments::setSelectedIndex(int index)
{
    for (size_t i = 0; i < buttons_.size(); ++i)
        buttons_[i]->setToggleState(static_cast<int>(i) == index, juce::dontSendNotification);
}

int SvfSegments::selectedIndex() const noexcept
{
    for (size_t i = 0; i < buttons_.size(); ++i)
        if (buttons_[i]->getToggleState()) return static_cast<int>(i);
    return -1;
}

#if defined(SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE)
DualSvfPanel::DualSvfPanel(SwaraXtAudioProcessor& processor) : processor_(processor)
{
    setName("Dual SVF controls");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (auto* label : { &requested_, &path_, &filter1Title_, &filter2Title_, &control2Title_,
                         &section2Note_ })
    {
        addAndMakeVisible(*label);
        setTextRole(*label, TextRole::parameterLabel);
        label->setJustificationType(juce::Justification::centred);
    }
    for (auto* label : { &requested_, &filter1Title_, &filter2Title_, &control2Title_ })
        setTextRole(*label, TextRole::sectionHeader);
    requested_.setJustificationType(juce::Justification::centredLeft);
    control2Title_.setText("FILTER 2 CONTROL", juce::dontSendNotification);
    filter1Title_.setText("FILTER 1", juce::dontSendNotification);
    filter2Title_.setText("FILTER 2", juce::dontSendNotification);
    for (auto* segments : { &routing_, &mode1_, &mode2_, &control2_ })
        addAndMakeVisible(*segments);
    cutoff2_ = std::make_unique<SwaraXtKnob>("CUTOFF 2");
    resonance2_ = std::make_unique<SwaraXtKnob>("RESONANCE 2");
    addAndMakeVisible(*cutoff2_);
    addAndMakeVisible(*resonance2_);
    cutoff2_->slider().setRange(0, 127, 1);
    resonance2_->slider().setRange(0, 63, 1);
    cutoff2_->slider().setName("Filter 2 cutoff / relative offset");
    resonance2_->slider().setName("Filter 2 resonance");
    cutoff2_->slider().setTooltip("Independent: 0-127. Relative: 64 = zero, 52 = -12 semitones, 76 = +12. CV1 matrix rows also retain their FX destination.");
    resonance2_->slider().setTooltip("Filter 2 resonance: 0-63. CV2 matrix rows also retain their FX destination.");
    control2_.buttonForTests(0).setTooltip("Follow: Filter 1 controls both cutoff and resonance");
    control2_.buttonForTests(1).setTooltip("Independent Filter 2 cutoff and resonance");
    control2_.buttonForTests(2).setTooltip("Cutoff offset from Filter 1; independent resonance; 64 = zero offset");
    cutoff2_->slider().onValueChange = [this] {
        processor_.setExperimentalSvfCutoff2(juce::roundToInt(cutoff2_->slider().getValue()));
        published();
    };
    resonance2_->slider().onValueChange = [this] {
        processor_.setExperimentalSvfResonance2(juce::roundToInt(resonance2_->slider().getValue()));
        published();
    };
    control2_.onSelect = [this](int index) {
        processor_.setExperimentalSvfControl2(static_cast<ShruthiSvfSection2Control>(index));
        published();
    };
    addAndMakeVisible(close_);
    close_.setTooltip("Close Dual SVF controls (Escape)");
    close_.onClick = [this] { if (closeRequested) closeRequested(); };
    routing_.onSelect = [this](int index) {
        processor_.setExperimentalSvfRouting(routes[static_cast<size_t>(index)]);
        published();
    };
    mode1_.onSelect = [this](int index) {
        processor_.setExperimentalSvfMode1(modes[static_cast<size_t>(index)]);
        published();
    };
    mode2_.onSelect = [this](int index) {
        processor_.setExperimentalSvfMode2(modes[static_cast<size_t>(index)]);
        published();
    };
    lookAndFeelChanged();
    sync(processor_.experimentalSvfSelection());
}

DualSvfPanel::~DualSvfPanel() = default;
juce::Slider& DualSvfPanel::cutoff2ForTests() noexcept { return cutoff2_->slider(); }
juce::Slider& DualSvfPanel::resonance2ForTests() noexcept { return resonance2_->slider(); }

void DualSvfPanel::published()
{
    if (selectionChanged) selectionChanged();
    else sync(processor_.experimentalSvfSelection());
}

void DualSvfPanel::sync(const ExperimentalSvfSelection& requested)
{
    routing_.setSelectedIndex(static_cast<int>(requested.routing));
    mode1_.setSelectedIndex(static_cast<int>(requested.mode1));
    mode2_.setSelectedIndex(static_cast<int>(requested.mode2));
    control2_.setSelectedIndex(static_cast<int>(requested.control2));
    const bool relative = requested.control2 == ShruthiSvfSection2Control::relative;
    cutoff2_->setLabel(relative ? "CUTOFF OFFSET" : "CUTOFF 2");
    cutoff2_->slider().textFromValueFunction = [relative](double value) {
        const int v = juce::roundToInt(value) - (relative ? 64 : 0);
        return (relative && v > 0 ? "+" : "") + juce::String(v) + (relative ? " st" : "");
    };
    cutoff2_->slider().valueFromTextFunction = [relative](const juce::String& value) {
        return static_cast<double>(value.getIntValue() + (relative ? 64 : 0));
    };
    cutoff2_->slider().setValue(requested.cutoff2, juce::dontSendNotification);
    cutoff2_->slider().updateText();
    resonance2_->slider().setValue(requested.resonance2, juce::dontSendNotification);
    const bool independent = requested.enabled && requested.control2 != ShruthiSvfSection2Control::legacyFollow;
    cutoff2_->setEnabled(independent);
    resonance2_->setEnabled(independent);
    cutoff2_->setAlpha(independent ? 1.0f : 0.45f);
    resonance2_->setAlpha(independent ? 1.0f : 0.45f);
    requested_.setText(requested.enabled ? "DUAL SVF ROUTING" : "CLASSIC IR3109  /  SELECT DUAL SVF TO EDIT",
                       juce::dontSendNotification);
    const bool section2Active = requested.routing != ShruthiSvfDualRouting::section1;
    section2Note_.setText(! section2Active ? "Filter 2 outside audible path"
        : (requested.control2 == ShruthiSvfSection2Control::legacyFollow ? "Shared cutoff / resonance"
            : (relative ? "Relative cutoff / independent resonance" : "Independent cutoff / resonance")),
                          juce::dontSendNotification);
    const char* paths[] = { u8"MIX \u2192 F1 \u2192 VCA", u8"MIX \u2192 F1 \u2192 F2 \u2192 VCA",
                            u8"MIX \u2192 (F1 + F2) \u2192 VCA" };
    path_.setText(juce::String::fromUTF8(paths[static_cast<size_t>(requested.routing)]), juce::dontSendNotification);
    for (auto* segments : { &routing_, &mode1_, &mode2_, &control2_ })
    {
        segments->setEnabled(requested.enabled);
        segments->setAlpha(requested.enabled ? 1.0f : 0.45f);
    }
    // Section 2 keeps its requested mode while the reference path bypasses it.
    mode2_.setAlpha(requested.enabled && section2Active ? 1.0f : 0.45f);
}

void DualSvfPanel::resized()
{
    const int width = getWidth() - 32;
    const int half = (width - 12) / 2;
    requested_.setBounds(16, 11, width - 64, 22);
    close_.setBounds(getWidth() - 70, 11, 54, 22);
    routing_.setBounds(16, 55, width, 24);
    path_.setBounds(16, 84, width, 18);
    filter1Title_.setBounds(16, 112, half, 18);
    filter2Title_.setBounds(28 + half, 112, half, 18);
    mode1_.setBounds(16, 134, half, 24);
    mode2_.setBounds(28 + half, 134, half, 24);
    control2Title_.setBounds(16, 182, width, 18);
    control2_.setBounds(16, 206, width, 24);
    cutoff2_->setBounds(16, 245, half, 78);
    resonance2_->setBounds(28 + half, 245, half, 78);
    section2Note_.setBounds(16, 329, width, 18);
}

void DualSvfPanel::paint(juce::Graphics& g)
{
    g.setColour(Palette::panel());
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(Palette::line());
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.75f), 6.0f, 1.5f);
    for (float y : { 43.0f, 170.0f })
        g.drawHorizontalLine(juce::roundToInt(y), 16.0f, static_cast<float>(getWidth() - 16));
}

void DualSvfPanel::lookAndFeelChanged()
{
    for (auto* label : { &requested_, &filter1Title_, &filter2Title_, &control2Title_ })
        label->setColour(juce::Label::textColourId, Palette::skin().primaryText);
    for (auto* label : { &path_, &section2Note_ })
        label->setColour(juce::Label::textColourId, Palette::skin().secondaryText);
    close_.setColour(juce::TextButton::textColourOffId, Palette::skin().primaryText);
    repaint();
}

bool DualSvfPanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && closeRequested)
    {
        closeRequested();
        return true;
    }
    return false;
}

#endif

}  // namespace swaraxt::ui
