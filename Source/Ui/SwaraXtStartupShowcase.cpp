// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ui/SwaraXtStartupShowcase.h"
#include "Ui/SwaraXtLookAndFeel.h"

#include <BinaryData.h>

#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif JUCE_MAC
#include "Ui/AppleShowcaseSession.h"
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
        || executable.containsIgnoreCase("vstscan") || executable.containsIgnoreCase("validator")
#if JUCE_MAC
        || executable.equalsIgnoreCase("auvaltool") || executable.equalsIgnoreCase("AudioComponentRegistrar")
#endif
        )
        return false;

    // Editor attachment and this claim run on the GUI thread.
#if JUCE_WINDOWS
    // The local atom table belongs to the host process. The marker also
    // survives a host unloading and later reloading the VST3 module.
    constexpr auto marker = L"MontroneDSP.SWARA-XT.StartupShowcase";
    return ::FindAtomW(marker) == 0 && ::AddAtomW(marker) != 0;
#elif JUCE_MAC
    return detail::claimAppleShowcaseSession();
#else
    static bool shown = false;
    return !std::exchange(shown, true);
#endif
}

StartupShowcase::StartupShowcase(SwaraXtLookAndFeel& appearance, std::function<void()> dismissed)
    : appearance_(appearance.font(TextRole::actionText).withHeight(13.0f)), dismissed_(std::move(dismissed))
{
    setLookAndFeel(&appearance_);
    setComponentID("swara-xt-pro-showcase");
    setTitle("SWARA XT PRO");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);
    setAlwaysOnTop(true);

    manufacturer_ = juce::Drawable::createFromImageData(BinaryData::montronedsp_wordmark_svg,
                                                        BinaryData::montronedsp_wordmark_svgSize);
    product_ = juce::Drawable::createFromImageData(BinaryData::swara_xt_pro_lockup_svg,
                                                   BinaryData::swara_xt_pro_lockup_svgSize);
    jassert(manufacturer_ != nullptr && product_ != nullptr);
    description_.setText("Classic IR3109, Dual SVF and Yellow Magic in one instrument.",
                         juce::dontSendNotification);
    description_.setFont(appearance.font(TextRole::aboutBody).withHeight(14.5f));
    description_.setJustificationType(juce::Justification::centred);
    description_.setColour(juce::Label::textColourId, paper.withAlpha(0.8f));
    description_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(description_);

    discover_.setComponentID("discover-swara-xt-pro");
    discover_.setTitle("Discover SWARA XT PRO in your browser");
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
    card_ = getLocalBounds().withSizeKeepingCentre(500, 254);
    auto content = card_.reduced(33, 25);
    description_.setBounds(content.withY(card_.getY() + 153).withHeight(28));
    auto actions = content.removeFromBottom(30).withSizeKeepingCentre(388, 30);
    discover_.setBounds(actions.removeFromLeft(198));
    actions.removeFromLeft(12);
    continue_.setBounds(actions);
}

void StartupShowcase::paint(juce::Graphics& graphics)
{
    graphics.fillAll(juce::Colours::black.withAlpha(0.73f));
    const auto bounds = card_.toFloat();
    graphics.setColour(ink);
    graphics.fillRoundedRectangle(bounds, 8.0f);
    graphics.setColour(gold.withAlpha(0.56f));
    graphics.drawRoundedRectangle(bounds.reduced(0.5f), 8.0f, 1.0f);
    const auto centred = [&bounds](float y, float width, float height) {
        return juce::Rectangle<float>{ width, height }.withCentre({ bounds.getCentreX(), bounds.getY() + y });
    };
    if (manufacturer_)
        manufacturer_->drawWithin(graphics, centred(43.0f, 112.0f, 28.0f), juce::RectanglePlacement::centred, 1.0f);
    if (product_)
        product_->drawWithin(graphics, centred(107.0f, 421.0f, 81.0f), juce::RectanglePlacement::centred, 1.0f);
    graphics.setColour(gold.withAlpha(0.25f));
    graphics.drawHorizontalLine(card_.getBottom() - 69, bounds.getX() + 33.0f, bounds.getRight() - 33.0f);
}

}  // namespace swaraxt::ui
