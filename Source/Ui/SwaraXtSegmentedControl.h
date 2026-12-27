// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>
#include <memory>
#include <vector>

namespace swaraxt::ui {
class SegmentedControl final : public juce::Component {
 public:
    SegmentedControl(const juce::String& name, const juce::StringArray& choices);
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
    std::vector<std::unique_ptr<juce::TextButton>> buttons_;
};


}  // namespace swaraxt::ui
