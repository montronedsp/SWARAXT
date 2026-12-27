// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Plugin/PluginProcessor.h"

#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    SwaraXtAudioProcessor instrument;
    juce::Array<juce::var> parameters;
    for (auto* parameter : instrument.getParameters())
    {
        const auto* identified = dynamic_cast<const juce::AudioProcessorParameterWithID*>(parameter);
        if (identified == nullptr)
            return 1;
        auto item = std::make_unique<juce::DynamicObject>();
        item->setProperty("id", identified->paramID);
        item->setProperty("name", parameter->getName(256));
        item->setProperty("label", parameter->getLabel());
        item->setProperty("version", parameter->getVersionHint());
        item->setProperty("steps", parameter->getNumSteps());
        item->setProperty("defaultNormalized", static_cast<double>(parameter->getDefaultValue()));
        item->setProperty("automatable", parameter->isAutomatable());
        item->setProperty("discrete", parameter->isDiscrete());
        item->setProperty("boolean", parameter->isBoolean());
        if (const auto* ranged = dynamic_cast<const juce::RangedAudioParameter*>(parameter))
        {
            const auto& range = ranged->getNormalisableRange();
            item->setProperty("minimum", static_cast<double>(range.start));
            item->setProperty("maximum", static_cast<double>(range.end));
            item->setProperty("interval", static_cast<double>(range.interval));
        }
        parameters.add(juce::var(item.release()));
    }

    juce::Array<juce::var> programs;
    if (instrument.getNumPrograms() != 45)
        return 2;
    for (int i = 0; i < instrument.getNumPrograms(); ++i)
    {
        instrument.setCurrentProgram(i);
        juce::MemoryBlock state;
        instrument.getStateInformation(state);
        if (state.getSize() == 0)
            return 3;
        auto entry = std::make_unique<juce::DynamicObject>();
        entry->setProperty("name", instrument.getProgramName(i));
        entry->setProperty("state", state.toBase64Encoding());
        programs.add(juce::var(entry.release()));
    }

    auto contract = std::make_unique<juce::DynamicObject>();
    contract->setProperty("parameters", parameters);
    contract->setProperty("factoryPrograms", programs);
    std::puts(juce::JSON::toString(juce::var(contract.release())).toRawUTF8());
    return 0;
}
