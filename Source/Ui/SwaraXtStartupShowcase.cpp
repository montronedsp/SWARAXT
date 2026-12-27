// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtStartupShowcase.h"
#include "Ui/SwaraXtLookAndFeel.h"

#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace swaraxt::ui {

namespace {
constexpr auto hold = std::chrono::seconds(3);
const juce::Colour gold(0xffe6c982);
const juce::Colour ink(0xff16191a);
const juce::Colour paper(0xfff0eee3);
constexpr auto proPage = "https://store.montronedsp.com/l/swara";
}

bool StartupShowcase::claimSession(juce::AudioProcessor::WrapperType wrapperType)
{
    if (wrapperType == juce::AudioProcessor::wrapperType_Undefined)
        return false;

    const auto host = juce::PluginHostType();
    const auto executable = juce::File(juce::PluginHostType::getHostPath()).getFileNameWithoutExtension();
    if (host.isPluginval() || host.isSteinbergTestHost() || host.isVBVSTScanner()
        || host.type == juce::PluginHostType::AUVal
        || executable.containsIgnoreCase("vstscan") || executable.containsIgnoreCase("validator"))
        return false;

    // Editor attachment and this claim run on the GUI thread.
#if JUCE_WINDOWS
    // The local atom table belongs to the host process. The marker also
    // survives a host unloading and later reloading the VST3 module.
    constexpr auto marker = L"MontroneDSP.SWARA-XT.StartupShowcase";
    return ::FindAtomW(marker) == 0 && ::AddAtomW(marker) != 0;
#else
    static bool shown = false;
    return !std::exchange(shown, true);
#endif
}

StartupShowcase::StartupShowcase(SwaraXtLookAndFeel& appearance, std::function<void()> dismissed)
    : appearance_(appearance.font(TextRole::actionText).withHeight(13.0f)), dismissed_(std::move(dismissed))
{
    setLookAndFeel(&appearance_);
    setComponentID("swara-pro-showcase");
    setTitle("SWARA PRO");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);
    setAlwaysOnTop(true);

    const auto label = [this](juce::Label& component, const char* text, juce::Font font, juce::Colour colour) {
        component.setText(juce::String::fromUTF8(text), juce::dontSendNotification);
        component.setFont(font);
        component.setJustificationType(juce::Justification::centredLeft);
        component.setColour(juce::Label::textColourId, colour);
        component.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(component);
    };
    label(studio_, "MONTRONEDSP", appearance.font(TextRole::sectionHeader).withExtraKerningFactor(0.13f), gold);
    label(heading_, "SWARA PRO", appearance.font(TextRole::aboutHeading).withHeight(58.0f), paper);
    label(description_, "Classic IR3109, Dual SVF and Yellow Magic in one instrument.",
          appearance.font(TextRole::aboutBody).withHeight(15.0f), paper.withAlpha(0.72f));

    discover_.setComponentID("discover-swara-pro");
    discover_.setTitle("Discover SWARA PRO in your browser");
    discover_.setColour(juce::TextButton::buttonColourId, gold);
    discover_.setColour(juce::TextButton::textColourOffId, ink);
    discover_.setColour(juce::ComboBox::outlineColourId, gold);
    discover_.onClick = [] { juce::URL(proPage).launchInDefaultBrowser(); };
    continue_.setComponentID("continue-to-swara-xt");
    continue_.setButtonText(juce::String::fromUTF8("CONTINUE IN 3\xe2\x80\xa6"));
    continue_.setColour(juce::TextButton::buttonColourId, ink.brighter(0.16f));
    continue_.setColour(juce::TextButton::textColourOffId, paper);
    continue_.setEnabled(false);
    continue_.onClick = [this] {
        if (std::chrono::steady_clock::now() >= deadline_)
            dismiss();
    };
    for (auto* button : { &discover_, &continue_ })
    {
        button->setWantsKeyboardFocus(true);
        addAndMakeVisible(*button);
    }
}

StartupShowcase::~StartupShowcase()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void StartupShowcase::begin()
{
    deadline_ = std::chrono::steady_clock::now() + hold;
    startTimer(25);
    grabKeyboardFocus();
}

void StartupShowcase::dismiss()
{
    stopTimer();
    setVisible(false);
    dismissed_();
}

void StartupShowcase::timerCallback()
{
    const auto remaining = deadline_ - std::chrono::steady_clock::now();
    if (remaining <= std::chrono::steady_clock::duration::zero())
    {
        continue_.setButtonText("CONTINUE TO SWARA XT");
        continue_.setEnabled(true);
        stopTimer();
        return;
    }

    const int seconds = static_cast<int>(std::chrono::ceil<std::chrono::seconds>(remaining).count());
    continue_.setButtonText(juce::String("CONTINUE IN ") + juce::String(seconds) + juce::String::fromUTF8("\xe2\x80\xa6"));
}

void StartupShowcase::resized()
{
    card_ = getLocalBounds().withSizeKeepingCentre(470, 240);
    auto content = card_.reduced(32, 25);
    studio_.setBounds(content.removeFromTop(20));
    heading_.setBounds(content.removeFromTop(70));
    description_.setBounds(content.removeFromTop(26));
    auto actions = content.removeFromBottom(30);
    discover_.setBounds(actions.removeFromLeft(167));
    actions.removeFromLeft(12);
    continue_.setBounds(actions.removeFromLeft(176));
}

void StartupShowcase::paint(juce::Graphics& graphics)
{
    graphics.fillAll(juce::Colours::black.withAlpha(0.73f));
    const auto bounds = card_.toFloat();
    graphics.setColour(ink);
    graphics.fillRoundedRectangle(bounds, 8.0f);
    graphics.setColour(gold.withAlpha(0.56f));
    graphics.drawRoundedRectangle(bounds.reduced(0.5f), 8.0f, 1.0f);
    graphics.setColour(gold);
    graphics.fillRect(bounds.getX() + 32.0f, bounds.getY() + 15.0f, 26.0f, 1.0f);
    graphics.setColour(gold.withAlpha(0.25f));
    graphics.drawHorizontalLine(card_.getBottom() - 69, bounds.getX() + 32.0f, bounds.getRight() - 32.0f);
}

}  // namespace swaraxt::ui
