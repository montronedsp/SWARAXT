// SPDX-FileCopyrightText: 2026 MontroneDSP
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"

namespace swaraxt::test {

// The sealed captures started from the 1.4.2 constructor's control values.
// Keep that stimulus independent of program ordering and out of the product.
inline void setReferenceStimulus(SwaraXtAudioProcessor& processor)
{
    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter))
            if (ranged->paramID != IDs::synthesisHd)
                ranged->setValueNotifyingHost(ranged->getDefaultValue());

    auto set = [&processor](const char* id, float value)
    {
        auto* parameter = processor.getApvts().getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };
    // The sealed FX references exercise the original native board.
    set(IDs::fxRenderer, 0);
    set(IDs::filterEnvDepth, 45);
    set(IDs::osc1Shape, 1);
    set(IDs::osc2Shape, 1);
    set(IDs::osc2Range, -12);
    set(IDs::mixSub, 64);
    set(IDs::env2Attack, 0);
    set(IDs::env2Decay, 40);
    set(IDs::env2Sustain, 100);
    set(IDs::env2Release, 40);
    set(IDs::filterCutoff, 600.0f);
    set(IDs::filterResonance, 0.35f);
    set(IDs::filterKeyTracking, 0.4f);
}

} // namespace swaraxt::test
