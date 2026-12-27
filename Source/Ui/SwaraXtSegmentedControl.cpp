// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtSegmentedControl.h"
#include "Ui/SwaraXtUiPalette.h"

namespace swaraxt::ui {

namespace {
class SegmentButton final : public juce::TextButton {
 public:
    using juce::TextButton::TextButton;
    void paintButton(juce::Graphics& g, bool over, bool down) override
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
        if (hasKeyboardFocus(false))
        {
            g.setColour(Palette::skin().focus);
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.5f), 4.0f, 1.5f);
        }
    }
};

}

SegmentedControl::SegmentedControl(const juce::String& name, const juce::StringArray& choices)
{
    setName(name);
    for (int i = 0; i < choices.size(); ++i)
    {
        auto button = std::make_unique<SegmentButton>(choices[i]);
        button->setName(name + ": " + choices[i]);
        button->setTitle(button->getName());
        button->setTooltip(button->getName());
        button->setWantsKeyboardFocus(true);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(1);
        button->onClick = [this, i] {
            // JUCE also notifies the radio button that is being switched off.
            if (buttons_[static_cast<size_t>(i)]->getToggleState() && onSelect) onSelect(i);
        };
        addAndMakeVisible(*button);
        buttons_.push_back(std::move(button));
    }
    lookAndFeelChanged();
}

void SegmentedControl::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(Palette::skin().primaryText.withAlpha(0.23f));
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
}

void SegmentedControl::resized()
{
    const int count = static_cast<int>(buttons_.size());
    int left = 0;
    for (int i = 0; i < count; ++i)
    {
        int right = getWidth() * (i + 1) / count;
        // Align the three-way Global rows, with room for NORMAL in the middle.
        if (count == 3 && i < 2)
            right = getWidth() * (i == 0 ? 30 : 68) / 100;
        buttons_[static_cast<size_t>(i)]->setBounds(left, 0, right - left, getHeight());
        left = right;
    }
}

void SegmentedControl::lookAndFeelChanged()
{
    for (auto& button : buttons_)
    {
        const auto ink = Palette::skin().primaryText;
        button->setColour(juce::TextButton::textColourOffId, ink.withAlpha(0.76f));
        button->setColour(juce::TextButton::textColourOnId, ink);
    }
}

void SegmentedControl::setOptionHelp(int index, const juce::String& text)
{
    option(index).setTitle(text);
    option(index).setTooltip(text);
}

void SegmentedControl::setSelectedIndex(int index)
{
    for (size_t i = 0; i < buttons_.size(); ++i)
        buttons_[i]->setToggleState(static_cast<int>(i) == index, juce::dontSendNotification);
}

int SegmentedControl::selectedIndex() const noexcept
{
    for (size_t i = 0; i < buttons_.size(); ++i)
        if (buttons_[i]->getToggleState()) return static_cast<int>(i);
    return -1;
}


}  // namespace swaraxt::ui
