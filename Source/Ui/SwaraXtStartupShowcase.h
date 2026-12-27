// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>
#include <chrono>
#include <functional>
#include <utility>

namespace swaraxt::ui {

class SwaraXtLookAndFeel;

class StartupShowcase final : public juce::Component, private juce::Timer {
 public:
    StartupShowcase(SwaraXtLookAndFeel& appearance, std::function<void()> dismissed);
    ~StartupShowcase() override;
    static bool claimSession(juce::AudioProcessor::WrapperType wrapperType);
    void begin();
    void dismiss();
    void paint(juce::Graphics& graphics) override;
    void resized() override;

 private:
    void timerCallback() override;

    class Appearance final : public juce::LookAndFeel_V4 {
     public:
        explicit Appearance(juce::Font buttonFont) : buttonFont_(std::move(buttonFont)) {}
        juce::Font getTextButtonFont(juce::TextButton&, int) override { return buttonFont_; }

     private:
        juce::Font buttonFont_;
    };

    Appearance appearance_;
    std::unique_ptr<juce::Drawable> manufacturer_, product_;
    juce::Label description_;
    juce::TextButton discover_ { "DISCOVER SWARA XT PRO" };
    juce::TextButton continue_;
    std::function<void()> dismissed_;
    std::chrono::steady_clock::time_point deadline_;
    juce::Rectangle<int> card_;
};

}  // namespace swaraxt::ui
