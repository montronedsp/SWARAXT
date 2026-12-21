// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <JuceHeader.h>

#include "Plugin/PluginProcessor.h"
#include "Plugin/ShruthiFactoryPresetData.h"
#include "Plugin/ShruthiFactoryPresets.h"
#include "Plugin/SwaraXtParameterLayout.h"

#include "shruthi/patch.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

namespace {

int failures = 0;

void expect(bool condition, const char* message)
{
    if (! condition)
    {
        std::printf("FAIL: %s\n", message);
        ++failures;
    }
}

float getFloat(const SwaraXtAudioProcessor& proc, const char* id)
{
    if (auto* param = proc.getApvts().getRawParameterValue(id))
        return param->load();
    return 0.0f;
}

int getInt(const SwaraXtAudioProcessor& proc, const char* id)
{
    return static_cast<int>(std::lround(getFloat(proc, id)));
}

std::string stateSignature(const SwaraXtAudioProcessor& proc)
{
    juce::MemoryBlock block;
    const_cast<SwaraXtAudioProcessor&>(proc).getStateInformation(block);
    return block.toBase64Encoding().toStdString();
}

bool nearlyEqual(float a, float b) noexcept
{
    const float absDiff = std::fabs(a - b);
    const float scale = std::fmax(1.0f, std::fmax(std::fabs(a), std::fabs(b)));
    return absDiff <= 1.0e-4f * scale;
}

void renderSmoke(SwaraXtAudioProcessor& proc, int midiNote)
{
    proc.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buffer(2, 512 * 8);
    buffer.clear();
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(100)), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, midiNote), 512 * 4);
    proc.processBlock(buffer, midi);
    proc.processBlock(buffer, midi);

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        const float* data = buffer.getReadPointer(channel);
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            expect(std::isfinite(data[sample]), "audio smoke finite output");
            expect(std::fabs(data[sample]) < 8.0f, "audio smoke bounded output");
        }
    }
}

void verifyOfficialImportParity()
{
    using Renderer = avrlib_hd::SynthesisRenderer;
    for (const auto renderer : {Renderer::original, Renderer::hd})
        for (std::size_t i = 0; i < swaraxt::kShruthiFactoryPresetCount; ++i)
        {
            const auto& record = swaraxt::kShruthiFactoryPresets[i];
            SwaraXtAudioProcessor actual(renderer);
            juce::String error;
            expect(actual.loadPresetEntry({record.displayName, {}, static_cast<int>(i), true}, error),
                   "explicit factory load succeeds");
            renderSmoke(actual, 60);
            SwaraXtAudioProcessor expected;
            for (auto* p : expected.getParameters()) p->setValueNotifyingHost(p->getDefaultValue());
            auto* selection = expected.getApvts().getParameter("synthesis.hd");
            expect(selection != nullptr, "factory fixture includes the renderer parameter");
            if (selection != nullptr)
                selection->setValueNotifyingHost(renderer == Renderer::hd ? 1.0f : 0.0f);
            shruthi::Patch patch {};
            expect(swaraxt::ShruthiFactoryPresets::decodePatch(record.bytes.data(), record.bytes.size(), patch),
                   "official patch decodes");
            swaraxt::ShruthiFactoryPresets::applyPatchToApvts(patch, expected.getApvts());
            for (auto* p : expected.getParameters())
            {
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
                    if (!nearlyEqual(getFloat(actual, ranged->paramID.toRawUTF8()),
                                     getFloat(expected, ranged->paramID.toRawUTF8())))
                    {
                        std::printf("FAIL: official %s param %s\n", record.displayName, ranged->paramID.toRawUTF8());
                        ++failures;
                    }
            }
            juce::MemoryBlock saved;
            actual.getStateInformation(saved);
            SwaraXtAudioProcessor restored;
            restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            for (auto* p : actual.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
                    expect(nearlyEqual(getFloat(actual, ranged->paramID.toRawUTF8()),
                                       getFloat(restored, ranged->paramID.toRawUTF8())), "official preset state roundtrip");
        }
}

void verifyMutableBank()
{
    std::set<std::string> signatures;
    for (std::size_t i = 0; i < swaraxt::kShruthiFactoryPresetCount; ++i)
    {
        const auto& record = swaraxt::kShruthiFactoryPresets[i];
        shruthi::Patch patch {};
        expect(swaraxt::ShruthiFactoryPresets::decodePatch(record.bytes.data(),
                                                           record.bytes.size(),
                                                           patch),
               "patch decode succeeds");

        SwaraXtAudioProcessor proc;
        proc.setCurrentProgram(swaraxt::kShruthiFactoryPresetStart + static_cast<int>(i));
        {
            expect(getInt(proc, swaraxt::IDs::osc1Shape) == patch.osc[0].shape,
                   "osc1 shape roundtrip");
            if (getInt(proc, swaraxt::IDs::osc1Option) != patch.osc[0].option)
            {
                std::printf("FAIL: %s mixer operator expected %u got %d (mod op1=%u)\n",
                            record.displayName,
                            static_cast<unsigned>(patch.osc[0].option),
                            getInt(proc, swaraxt::IDs::osc1Option),
                            static_cast<unsigned>(patch.ops_[0].op));
                ++failures;
            }
            expect(getInt(proc, swaraxt::IDs::lfo1Wave) == patch.lfo[0].waveform,
                   "LFO1 waveform roundtrip");
            expect(getInt(proc, swaraxt::IDs::lfo2Wave) == patch.lfo[1].waveform,
                   "LFO2 waveform roundtrip");
            expect(getInt(proc, swaraxt::IDs::mixBalance)
                       == juce::jmin(127, static_cast<int>(patch.mix_balance) * 2),
                   "mix balance roundtrip");
        }
        signatures.insert(stateSignature(proc));
        for (const int note : { 36, 48, 60 })
            renderSmoke(proc, note);
    }
    expect(static_cast<int>(signatures.size()) == 40, "40 unique Mutable states");
}

void verifyMainOperatorIsIndependentFromModOperators()
{
    SwaraXtAudioProcessor proc;
    shruthi::Patch patch {};
    patch.osc[0].option = shruthi::OP_RING_MOD;
    patch.ops_[0].op = shruthi::OP_CV_XOR;
    swaraxt::ShruthiFactoryPresets::applyPatchToApvts(patch, proc.getApvts());
    expect(getInt(proc, swaraxt::IDs::osc1Option) == shruthi::OP_RING_MOD,
           "factory import keeps main mixer operator independent from modulation Op 1");
}

void verifyProgramLayout()
{
    SwaraXtAudioProcessor proc;
    expect(proc.getNumPrograms() == 40, "only the imported bank is exposed to hosts");
    expect(proc.getProgramName(0) == "Flo bass" && proc.getProgramName(39) == "lazrBird",
           "first and last original programs");
    const auto entries = proc.getPresetEntries();
    std::set<juce::String> names;
    int count = 0;
    for (const auto& entry : entries)
    {
        if (!entry.isFactory) continue;
        expect(count < proc.getNumPrograms() && entry.factoryIndex == count
               && proc.getProgramName(count) == entry.name
               && entry.name == swaraxt::kShruthiFactoryPresets[count].displayName
               && names.insert(entry.name).second, "unique ordered host and browser program");
        ++count;
    }
    expect(count == proc.getNumPrograms(), "factory browser matches the complete manifest");
}

}  // namespace

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::ignoreUnused(argc, argv);
    verifyProgramLayout();
    verifyOfficialImportParity();
    verifyMutableBank();
    verifyMainOperatorIsIndependentFromModOperators();

    if (failures == 0)
        std::printf("ShruthiFactoryPresetTests: PASS\n");
    else
        std::printf("ShruthiFactoryPresetTests: FAIL (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
