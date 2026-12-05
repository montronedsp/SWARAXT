// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <JuceHeader.h>

#include <cmath>
#include <cstdio>
#include <array>
#include <vector>

#include "Plugin/PluginEditor.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"
#include "shruthi/patch.h"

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

float maxParameterDifference(const SwaraXtAudioProcessor& a, const SwaraXtAudioProcessor& b)
{
    float maxDiff = 0.0f;
    const auto& paramsA = a.getParameters();
    const auto& paramsB = b.getParameters();
    expect(paramsA.size() == paramsB.size(), "parameter count matches");
    const int count = juce::jmin(static_cast<int>(paramsA.size()),
                                static_cast<int>(paramsB.size()));
    for (int i = 0; i < count; ++i)
    {
        if (paramsA[static_cast<size_t>(i)] != nullptr
            && paramsB[static_cast<size_t>(i)] != nullptr)
        {
            const float diff = std::abs(paramsA[static_cast<size_t>(i)]->getValue()
                                        - paramsB[static_cast<size_t>(i)]->getValue());
            maxDiff = std::max(maxDiff, diff);
        }
    }
    return maxDiff;
}

void setFloat(SwaraXtAudioProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.getApvts().getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void setInt(SwaraXtAudioProcessor& processor, const char* id, int value)
{
    if (auto* parameter = processor.getApvts().getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(value)));
}

juce::MemoryBlock captureState(SwaraXtAudioProcessor& processor)
{
    juce::MemoryBlock data;
    processor.getStateInformation(data);
    return data;
}

void restoreState(SwaraXtAudioProcessor& processor, const juce::MemoryBlock& data)
{
    processor.setStateInformation(data.getData(), static_cast<int>(data.getSize()));
}

void processControlState(SwaraXtAudioProcessor& processor)
{
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);
}

void customizeSound(SwaraXtAudioProcessor& processor)
{
    processor.setCurrentProgram(0);
    setFloat(processor, swaraxt::IDs::filterCutoff, 1337.0f);
    setFloat(processor, swaraxt::IDs::filterResonance, 0.61f);
    setInt(processor, swaraxt::IDs::osc1Shape, 4);
    setInt(processor, swaraxt::IDs::osc2Range, -7);
    setFloat(processor, swaraxt::IDs::env1Attack, 12.0f);
    setFloat(processor, swaraxt::IDs::env1Decay, 88.0f);
    setFloat(processor, swaraxt::IDs::lfo1Rate, 77.0f);
    setInt(processor, swaraxt::IDs::lfo2Wave, 2);
}

float renderPeak(SwaraXtAudioProcessor& processor)
{
    processor.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buffer(2, 4096);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 2048);
    processor.processBlock(buffer, midi);
    return buffer.getMagnitude(0, buffer.getNumSamples());
}

void testMalformedStatePreservesParameters()
{
    SwaraXtAudioProcessor source;
    customizeSound(source);
    const auto saved = captureState(source);
    for (bool prepareFirst : {false, true}) {
        SwaraXtAudioProcessor restored;
        restoreState(restored, saved);
        if (prepareFirst) restored.prepareToPlay(48000, 128);
        const int size = static_cast<int>(saved.getSize());
        for (int length : {0, 1, 4, 8, 9, size / 2, size - 1}) {
            restored.setStateInformation(saved.getData(), length);
            expect(maxParameterDifference(source, restored) == 0,
                   "truncated state preserves the previous parameter snapshot");
        }
        auto corrupted = saved;
        static_cast<unsigned char*>(corrupted.getData())[0] ^= 0xff;
        restoreState(restored, corrupted);
        expect(maxParameterDifference(source, restored) == 0,
               "invalid state magic preserves the previous parameter snapshot");
        restored.setStateInformation(nullptr, 0);
        expect(maxParameterDifference(source, restored) == 0, "empty state is harmless");
        if (!prepareFirst) restored.prepareToPlay(48000, 128);
        processControlState(restored);
        restoreState(restored, saved);
        processControlState(restored);
        expect(maxParameterDifference(source, restored) == 0,
               "valid state still restores after malformed input");
    }
}

void testProcessorOnlyRestore()
{
    SwaraXtAudioProcessor source;
    customizeSound(source);
    const auto saved = captureState(source);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    const float diff = maxParameterDifference(source, restored);
    expect(diff == 0.0f, "processor-only restore preserves every parameter");
}

void testHostProgramReassertDoesNotReload()
{
    SwaraXtAudioProcessor source;
    source.setCurrentProgram(swaraxt::kShruthiFactoryPresetStart + 3);
    setFloat(source, swaraxt::IDs::filterCutoff, 2222.0f);
    setFloat(source, swaraxt::IDs::filterResonance, 0.42f);
    const auto saved = captureState(source);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    expect(restored.getCurrentProgram() == source.getCurrentProgram(),
           "restored program index matches serialized metadata");
    restored.setCurrentProgram(0);
    const float diff = maxParameterDifference(source, restored);
    expect(diff == 0.0f,
           "post-restore setCurrentProgram does not reload factory preset data");
}

void testEditorOpenAfterRestore()
{
    SwaraXtAudioProcessor processor;
    customizeSound(processor);
    const auto saved = captureState(processor);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    const float before = maxParameterDifference(processor, restored);

    SwaraXtAudioProcessorEditor editor(restored);
    const float after = maxParameterDifference(processor, restored);
    expect(before == 0.0f, "restored state matches source before editor");
    expect(after == 0.0f, "editor open does not change synthesis state");
}

void testRepeatedEditorOpenClose()
{
    SwaraXtAudioProcessor processor;
    customizeSound(processor);
    const auto saved = captureState(processor);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);

    for (int i = 0; i < 4; ++i)
    {
        auto editor = std::make_unique<SwaraXtAudioProcessorEditor>(restored);
        editor.reset();
    }

    const float diff = maxParameterDifference(processor, restored);
    expect(diff == 0.0f, "repeated editor open/close leaves state unchanged");
}

void testExplicitPresetSelectionAfterPrepare()
{
    SwaraXtAudioProcessor processor;
    customizeSound(processor);
    const auto saved = captureState(processor);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    restored.prepareToPlay(48000.0, 512);
    juce::String error;
    expect(restored.loadPresetEntry({ {}, {}, 1, true }, error),
           "explicit preset selection after prepare succeeds");

    const float cutoff = swaraxt::getParameterValue(restored.getApvts(), swaraxt::IDs::filterCutoff);
    expect(std::abs(cutoff - 3500.0f) < 0.1f,
           "explicit preset selection after prepare loads target factory preset");

    restoreState(restored, saved);
    const float diff = maxParameterDifference(processor, restored);
    expect(diff == 0.0f, "subsequent DAW state restore overrides program selection");
}

void testMultiplePresetRoundtrips()
{
    const std::vector<int> programs {
        0,
        2,
        swaraxt::kShruthiFactoryPresetStart + 5,
        swaraxt::kUserFactoryPresetStart
    };

    for (const int program : programs)
    {
        SwaraXtAudioProcessor source;
        source.setCurrentProgram(program);
        setFloat(source, swaraxt::IDs::filterCutoff, 1500.0f + static_cast<float>(program));
        setInt(source, swaraxt::IDs::osc1Shape, (program % 8) + 1);
        const auto saved = captureState(source);

        SwaraXtAudioProcessor restored;
        restoreState(restored, saved);
        restored.setCurrentProgram(0);
        const float diff = maxParameterDifference(source, restored);
        expect(diff == 0.0f, "multiple preset indices survive host program reassert");
    }
}

void testCustomizedFactoryPresetRestore()
{
    SwaraXtAudioProcessor source;
    source.setCurrentProgram(swaraxt::kShruthiFactoryPresetStart + 10);
    setFloat(source, swaraxt::IDs::filterCutoff, 876.0f);
    setFloat(source, swaraxt::IDs::filterResonance, 0.73f);
    setInt(source, swaraxt::IDs::osc1Shape, 9);
    const auto saved = captureState(source);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    restored.setCurrentProgram(0);
    expect(std::abs(swaraxt::getParameterValue(restored.getApvts(), swaraxt::IDs::filterCutoff)
                    - 876.0f) < 0.1f,
           "customized cutoff survives restore");
    expect(std::abs(swaraxt::getParameterValue(restored.getApvts(), swaraxt::IDs::filterResonance)
                    - 0.73f) < 0.001f,
           "customized resonance survives restore");
}

void testAudioEquivalence()
{
    SwaraXtAudioProcessor source;
    customizeSound(source);
    const auto saved = captureState(source);
    const float sourcePeak = renderPeak(source);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    restored.setCurrentProgram(0);
    const float restoredPeak = renderPeak(restored);
    expect(std::abs(sourcePeak - restoredPeak) < 1.0e-4f,
           "restored processor renders equivalent deterministic output");
}

void testFilterSelectionRoundtrip()
{
    using Selection = swaraxt::ExperimentalSvfSelection;
    using Mode = swaraxt::ShruthiSvf2pMode;
    using Routing = swaraxt::ShruthiSvfDualRouting;
    using Control = swaraxt::ShruthiSvfSection2Control;
    SwaraXtAudioProcessor source, restored;
    const auto matches = [](const Selection& a, const Selection& b) {
        return a.enabled == b.enabled && a.mode1 == b.mode1 && a.mode2 == b.mode2
            && a.routing == b.routing && a.control2 == b.control2
            && a.cutoff2 == b.cutoff2 && a.resonance2 == b.resonance2;
    };
    struct Domain { uint8_t cutoff, resonance; };
    const Domain domains[] { { 0, 0 }, { 64, 32 }, { 127, 63 } };
    restored.prepareToPlay(48000, 128);
    for (bool hd : { false, true })
        for (bool dual : { false, true })
            for (int routing = 0; routing < 3; ++routing)
                for (int mode1 = 0; mode1 < 3; ++mode1)
                    for (int mode2 = 0; mode2 < 3; ++mode2)
                        for (int control = 0; control < 3; ++control)
    {
        const auto domain = domains[(routing + mode1 + mode2 + control) % 3];
        const Selection input { dual, static_cast<Routing>(routing), static_cast<Mode>(mode1),
            static_cast<Mode>(mode2), static_cast<Control>(control), domain.cutoff, domain.resonance };
        setInt(source, swaraxt::IDs::synthesisHd, hd ? 1 : 0);
        source.setFilterSelection(input);
        restoreState(restored, captureState(source));
        expect(matches(restored.experimentalSvfSelection(), input), "immediate save preserves all requested filter fields");
        processControlState(restored);
        expect(matches(restored.engineForTests().appliedFilterSelectionForTests(), input),
               "prepared headless restore applies every field");
        expect((swaraxt::getParameterValue(restored.getApvts(), swaraxt::IDs::synthesisHd) >= .5f) == hd,
               "filter restore preserves saved renderer selection");
    }

    auto toTree = [](const juce::MemoryBlock& bytes) {
        return juce::ValueTree::fromXml(*juce::AudioProcessor::getXmlFromBinary(bytes.getData(),
                                                                          static_cast<int>(bytes.getSize())));
    };
    auto toBinary = [](const juce::ValueTree& tree) {
        juce::MemoryBlock data;
        juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), data);
        return data;
    };
    const auto accepted = captureState(restored);
    for (int fault = 0; fault < 12; ++fault)
    {
        auto tree = toTree(accepted);
        auto filter = tree.getChildWithName("FILTER_SELECTION");
        switch (fault)
        {
            case 0: tree.addChild(filter.createCopy(), -1, nullptr); break;
            case 1: filter.removeProperty("mode1", nullptr); break;
            case 2: filter.setProperty("mode1", "3", nullptr); break;
            case 3: filter.setProperty("mode2", "-1", nullptr); break;
            case 4: filter.setProperty("model", "2", nullptr); break;
            case 5: filter.setProperty("routing", "3", nullptr); break;
            case 6: filter.setProperty("control2", "none", nullptr); break;
            case 7: filter.setProperty("cutoff2", "128", nullptr); break;
            case 8: filter.setProperty("cutoff2", "1.5", nullptr); break;
            case 9: filter.setProperty("resonance2", "64", nullptr); break;
            case 10: filter.addChild(juce::ValueTree("FILTER_SELECTION"), -1, nullptr); break;
            case 11: filter.setProperty("extra", "0", nullptr); break;
        }
        restoreState(restored, toBinary(tree));
        expect(restored.lastRestoreResult() == SwaraXtAudioProcessor::RestoreResult::invalid
            && captureState(restored) == accepted, "malformed filter state rejects without partial publication");
    }
    const auto duplicateText = toTree(accepted).createXml()->toString()
        .replaceFirstOccurrenceOf("<FILTER_SELECTION ", R"(<FILTER_SELECTION model="0" )");
    auto duplicateXml = juce::parseXML(duplicateText);
    const auto* duplicateRecord = duplicateXml != nullptr
        ? duplicateXml->getChildByName("FILTER_SELECTION") : nullptr;
    expect(duplicateRecord != nullptr && duplicateRecord->getNumAttributes() == 8,
           "duplicate field survives the XML parser and would alias on ValueTree conversion");
    if (duplicateRecord != nullptr)
    {
        juce::MemoryBlock duplicate;
        juce::AudioProcessor::copyXmlToBinary(*duplicateXml, duplicate);
        restoreState(restored, duplicate);
        expect(restored.lastRestoreResult() == SwaraXtAudioProcessor::RestoreResult::invalid
            && captureState(restored) == accepted, "duplicate XML field rejects before parameter publication");
    }
    auto legacy = toTree(accepted);
    legacy.removeChild(legacy.getChildWithName("FILTER_SELECTION"), nullptr);
    legacy.setProperty("stateVersion", 3, nullptr);
    restoreState(restored, toBinary(legacy));
    expect(matches(restored.experimentalSvfSelection(), {}), "legacy host state restores canonical Classic");

    const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("swara-filter-state-" + juce::Uuid().toString());
    source.setUserPresetDirectoryForTests(directory);
    restored.setUserPresetDirectoryForTests(directory);
    const Selection user { true, Routing::parallel, Mode::bandPass, Mode::highPass,
                           Control::relative, 17, 61 };
    source.setFilterSelection(user);
    juce::String error;
    expect(source.saveUserPreset("Dual Parallel", false, error), "user preset saves requested Dual configuration");
    source.setFilterSelection({});
    restored.setSequenceLocked(true);
    restored.sequenceState().setLength(8);
    const SwaraXtAudioProcessor::PresetEntry file {
        "Dual Parallel", directory.getChildFile("Dual Parallel.swaraxtpreset"), -1, false
    };
    expect(restored.loadPresetEntry(file, error) && matches(restored.experimentalSvfSelection(), user)
        && restored.sequenceState().snapshot().length == 8,
        "user preset restores complete filter while Sequence Lock retains its own state");
    for (int i = 0; i < 8; ++i) processControlState(restored);
    expect(matches(restored.engineForTests().appliedFilterSelectionForTests(), user),
           "Sequence Lock still allows the real filter transition");
    const auto rejectedFile = directory.getChildFile("Malformed.swaraxtpreset");
    auto malformed = toTree(captureState(restored));
    malformed.getChildWithName("FILTER_SELECTION").setProperty("control2", "99", nullptr);
    const auto rejected = toBinary(malformed);
    expect(rejectedFile.replaceWithData(rejected.getData(), rejected.getSize())
            && !restored.loadPresetEntry({"Malformed", rejectedFile, -1, false}, error)
            && matches(restored.experimentalSvfSelection(), user),
           "malformed user preset leaves the previously accepted Dual selection intact");
    const auto oldFile = directory.getChildFile("Legacy.swaraxtpreset");
    const auto old = toBinary(legacy);
    expect(oldFile.replaceWithData(old.getData(), old.getSize())
            && restored.loadPresetEntry({"Legacy", oldFile, -1, false}, error)
            && matches(restored.experimentalSvfSelection(), {}),
           "legacy user preset deterministically restores canonical Classic");
    const auto entries = restored.getPresetEntries();
    for (const auto& entry : entries)
        if (entry.isFactory)
        {
            restored.setFilterSelection(user);
            expect(restored.loadPresetEntry(entry, error) && matches(restored.experimentalSvfSelection(), {}),
                   "every factory bank defaults to the canonical Classic selection");
        }
    const auto examples = juce::SystemStats::getEnvironmentVariable("SWARAXT_INTEGRATION_PRESET_OUTPUT", {});
    if (examples.isNotEmpty())
    {
        source.setUserPresetDirectoryForTests(juce::File(examples));
        source.setFilterSelection(user);
        expect(source.saveUserPreset("Dual Parallel Relative", true, error), "export Parallel example");
        source.setFilterSelection({true, Routing::serial, Mode::lowPass, Mode::highPass,
                                   Control::independent, 61, 43});
        expect(source.saveUserPreset("Dual Serial Independent", true, error), "export Serial example");
        source.setFilterSelection({false, Routing::parallel, Mode::lowPass, Mode::bandPass,
                                   Control::independent, 94, 37});
        expect(source.saveUserPreset("Classic with Latent Dual", true, error), "export latent Dual example");
    }
    directory.deleteRecursively();
}

void testFilterQualityDefaultAndStateLifecycle()
{
    SwaraXtAudioProcessor fresh;
    expect(fresh.filterQuality() == swaraxt::FilterQuality::normal,
           "fresh processor uses the Normal preference of the historical test fixture");
    fresh.prepareToPlay(48000.0, 128);
    expect(fresh.engineForTests().filter().quality() == swaraxt::FilterQuality::normal,
           "prepareToPlay applies the Normal filter path");

    auto legacyState = captureState(fresh);
    auto legacyXml = juce::AudioProcessor::getXmlFromBinary(
        legacyState.getData(), static_cast<int>(legacyState.getSize()));
    expect(legacyXml != nullptr, "captured quality state is valid XML");
    if (legacyXml != nullptr)
    {
        auto tree = juce::ValueTree::fromXml(*legacyXml);
        expect(tree.isValid(), "captured quality state is a valid ValueTree");
        tree.removeProperty("filterQuality", nullptr);
        if (auto withoutQuality = tree.createXml())
            juce::AudioProcessor::copyXmlToBinary(*withoutQuality, legacyState);
    }
    SwaraXtAudioProcessor legacyRestored;
    legacyRestored.setFilterQuality(swaraxt::FilterQuality::high);
    restoreState(legacyRestored, legacyState);
    expect(legacyRestored.filterQuality() == swaraxt::FilterQuality::normal,
           "state without a quality property uses the new Normal default");

    const std::array qualities {
        swaraxt::FilterQuality::eco,
        swaraxt::FilterQuality::normal,
        swaraxt::FilterQuality::high
    };

    for (const auto quality : qualities)
    {
        SwaraXtAudioProcessor source;
        source.setFilterQuality(quality);
        source.setCurrentProgram(1);
        expect(source.filterQuality() == quality,
               "factory preset selection preserves explicit filter quality");
        const auto saved = captureState(source);

        SwaraXtAudioProcessor restored;
        restoreState(restored, saved);
        expect(restored.filterQuality() == quality,
               "state restore preserves explicit filter quality");
        restored.setCurrentProgram(0);
        expect(restored.filterQuality() == quality,
               "host program callback preserves restored filter quality");
        restored.prepareToPlay(96000.0, 257);
        expect(restored.filterQuality() == quality,
               "prepareToPlay preserves restored filter quality");
        expect(restored.engineForTests().filter().quality() == quality,
               "restored quality reaches the live filter");

        for (int editorPass = 0; editorPass < 2; ++editorPass)
        {
            auto editor = std::make_unique<SwaraXtAudioProcessorEditor>(restored);
            editor.reset();
            expect(restored.filterQuality() == quality,
                   "editor recreation preserves processor filter quality");
        }
    }
}

void testFilterQualityOwnership()
{
    using Q = swaraxt::FilterQuality;
    using Prefs = swaraxt::ui::UiPreferences;
    const auto directory = juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("swara-quality-" + juce::Uuid().toString());
    SwaraXtAudioProcessor untouched, processor;
    processor.setUserPresetDirectoryForTests(directory);
    processor.prepareToPlay(48000, 128);
    juce::String error;
    const std::array values { Q::high, Q::normal, Q::eco };
    for (auto quality : values)
    {
        {
            SwaraXtAudioProcessorEditor editor(processor);
            editor.contextMenuCallbackForTests()(301 + static_cast<int>(quality));
        }
        SwaraXtAudioProcessor newInstance;
        expect(Prefs::loadFilterQuality() == quality && newInstance.filterQuality() == quality,
               "an explicit quality selection is the headless default for new processors");
        expect(untouched.filterQuality() == Q::normal, "changing a global default never changes an existing instance");
        expect(processor.loadPresetEntry(processor.getPresetEntries().front(), error)
            && processor.filterQuality() == quality, "factory browsing retains the processing preference");

        const auto hostState = captureState(processor);
        expect(processor.saveUserPreset("Quality policy", true, error), "user preset saves");
        const auto userFile = directory.getChildFile("Quality policy.swaraxtpreset");
        juce::MemoryBlock userData;
        expect(userFile.loadFileAsData(userData), "saved user file is readable");
        auto user = juce::AudioProcessor::getXmlFromBinary(userData.getData(), static_cast<int>(userData.getSize()));
        expect(user != nullptr && !user->hasAttribute("filterQuality"), "new user presets omit instance quality");
        if (user == nullptr)
            break;

        const auto otherQuality = values[(static_cast<std::size_t>(quality) + 1) % values.size()];
        processor.setFilterQuality(otherQuality);
        expect(processor.loadPresetEntry({"New", userFile, -1, false}, error)
            && processor.filterQuality() == otherQuality, "new user presets preserve current instance quality");
        const auto oldFile = directory.getChildFile("Old.swaraxtpreset");
        for (bool hasQuality : { false, true })
        {
            user->setAttribute("stateVersion", 3);
            if (hasQuality)
                user->setAttribute("filterQuality", static_cast<int>(quality));
            juce::MemoryBlock legacy;
            juce::AudioProcessor::copyXmlToBinary(*user, legacy);
            expect(oldFile.replaceWithData(legacy.getData(), legacy.getSize())
                && processor.loadPresetEntry({"Old", oldFile, -1, false}, error)
                && processor.filterQuality() == otherQuality, "legacy user presets ignore present or missing quality");
        }

        // A project may choose a different quality from the persistent default.
        auto project = juce::AudioProcessor::getXmlFromBinary(hostState.getData(), static_cast<int>(hostState.getSize()));
        project->setAttribute("filterQuality", static_cast<int>(otherQuality));
        juce::MemoryBlock alternate;
        juce::AudioProcessor::copyXmlToBinary(*project, alternate);
        restoreState(newInstance, alternate);
        expect(newInstance.filterQuality() == otherQuality && Prefs::loadFilterQuality() == quality,
               "host restore sets instance quality without replacing the global default");
        for (int i = 0; i < 2; ++i)
        {
            SwaraXtAudioProcessorEditor reopened(newInstance);
            expect(newInstance.filterQuality() == otherQuality, "editor recreation never writes quality");
        }
        newInstance.prepareToPlay(96000, 128);
        expect(newInstance.engineForTests().filter().quality() == otherQuality, "reprepare adopts the saved processing quality");
        newInstance.setExperimentalSvfEnabled(true);
        for (int i = 0; i < 8; ++i) processControlState(newInstance);
        newInstance.setExperimentalSvfEnabled(false);
        for (int i = 0; i < 8; ++i) processControlState(newInstance);
        expect(newInstance.filterQuality() == otherQuality
            && newInstance.engineForTests().filter().quality() == otherQuality,
            "returning from Dual retains the requested Classic quality");

        project->removeAttribute("filterQuality");
        juce::AudioProcessor::copyXmlToBinary(*project, alternate);
        restoreState(newInstance, alternate);
        expect(newInstance.filterQuality() == Q::normal && Prefs::loadFilterQuality() == quality,
               "legacy host state defaults to Normal without changing the persistent preference");
    }

    const auto invalid = directory.getChildFile("invalid.settings");
    SwaraXtAudioProcessor defaults(avrlib_hd::SynthesisRenderer::hd, invalid);
    defaults.prepareToPlay(48000, 128);
    expect(defaults.filterQuality() == Q::eco && defaults.engineForTests().filter().quality() == Q::eco
        && swaraxt::getParameterValue(defaults.getApvts(), swaraxt::IDs::synthesisHd) == 1.0f,
        "empty preferences start the shipping renderer and Classic filter in HD and Eco");
    expect(invalid.replaceWithText("<broken") && Prefs::loadFilterQuality(invalid) == Q::eco,
           "malformed preference file defaults to Eco");
    {
        juce::PropertiesFile::Options options;
        juce::PropertiesFile prefs(invalid, options);
        prefs.setValue("filter_quality", "ultra");
        expect(prefs.saveIfNeeded() && Prefs::loadFilterQuality(invalid) == Q::eco,
               "unsupported preference value defaults to Eco");
    }
    defaults.selectFilterQuality(Q::high);
    SwaraXtAudioProcessor explicitDefault(avrlib_hd::SynthesisRenderer::hd, invalid);
    expect(explicitDefault.filterQuality() == Q::high,
           "saved explicit quality takes precedence over the new Eco default");
    Prefs::saveFilterQuality(Q::normal);
    directory.deleteRecursively();
}

void testLfoPresetSwitchAndMatrixRoundtrip()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 128);
    SwaraXtAudioProcessorEditor editor(processor);
    const std::array<int, 5> amounts { -63, -1, 0, 1, 63 };

    auto applyAndCheck = [&](int lfo1, int lfo2, int salt) {
        setInt(processor, swaraxt::IDs::lfo1Wave, lfo1);
        setInt(processor, swaraxt::IDs::lfo2Wave, lfo2);
        for (int row = 0; row < shruthi::kModulationMatrixSize; ++row)
        {
            const auto prefix = "mod.row" + juce::String(row + 1);
            setInt(processor, (prefix + ".source").toRawUTF8(),
                   (row * 7 + salt) % shruthi::kNumModulationSources);
            setInt(processor, (prefix + ".destination").toRawUTF8(),
                   (row * 5 + salt) % shruthi::kNumModulationDestinations);
            setInt(processor, (prefix + ".amount").toRawUTF8(),
                   amounts[static_cast<size_t>((row + salt) % amounts.size())]);
        }
        processControlState(processor);

        const auto& part = processor.engineForTests().shruthiPart();
        expect(part.patch().lfo[0].waveform == lfo1, "preset switch updates LFO1 patch");
        expect(part.patch().lfo[1].waveform == lfo2, "preset switch updates LFO2 patch");
        expect(part.lfo_shape_for_tests(0) == lfo1, "preset switch updates live LFO1");
        expect(part.lfo_shape_for_tests(1) == lfo2, "preset switch updates live LFO2");
        expect(editor.lfoWaveComboForTests(0).getSelectedId() == lfo1 + 1,
               "open editor displays the switched LFO1 waveform");
        expect(editor.lfoWaveComboForTests(1).getSelectedId() == lfo2 + 1,
               "open editor displays the switched LFO2 waveform");
    };

    applyAndCheck(shruthi::LFO_WAVEFORM_SQUARE, shruthi::LFO_WAVEFORM_TRIANGLE, 0);
    applyAndCheck(shruthi::LFO_WAVEFORM_RAMP, shruthi::LFO_WAVEFORM_S_H, 1);
    applyAndCheck(shruthi::LFO_WAVEFORM_WAVE_10, shruthi::LFO_WAVEFORM_SQUARE, 2);
    applyAndCheck(shruthi::LFO_WAVEFORM_SQUARE, shruthi::LFO_WAVEFORM_TRIANGLE, 0);
    applyAndCheck(shruthi::LFO_WAVEFORM_RAMP, shruthi::LFO_WAVEFORM_S_H, 1);

    setInt(processor, swaraxt::IDs::lfo1Wave, shruthi::LFO_WAVEFORM_WAVE_16);
    setInt(processor, swaraxt::IDs::lfo2Wave, shruthi::LFO_WAVEFORM_WAVE_10);
    for (int row = 0; row < shruthi::kModulationMatrixSize; ++row)
    {
        const auto prefix = "mod.row" + juce::String(row + 1);
        setInt(processor, (prefix + ".source").toRawUTF8(),
               (row * 11) % shruthi::kNumModulationSources);
        setInt(processor, (prefix + ".destination").toRawUTF8(),
               (row * 13) % shruthi::kNumModulationDestinations);
        setInt(processor, (prefix + ".amount").toRawUTF8(),
               amounts[static_cast<size_t>(row % amounts.size())]);
    }
    const auto saved = captureState(processor);

    SwaraXtAudioProcessor restored;
    restoreState(restored, saved);
    restored.prepareToPlay(48000.0, 128);
    processControlState(restored);
    {
        SwaraXtAudioProcessorEditor reopened(restored);
        expect(reopened.lfoWaveComboForTests(0).getSelectedId()
                   == shruthi::LFO_WAVEFORM_WAVE_16 + 1,
               "reopened editor displays restored LFO1 waveform");
        expect(reopened.lfoWaveComboForTests(1).getSelectedId()
                   == shruthi::LFO_WAVEFORM_WAVE_10 + 1,
               "reopened editor displays restored LFO2 waveform");
    }
    const auto& patch = restored.engineForTests().shruthiPart().patch();
    expect(patch.lfo[0].waveform == shruthi::LFO_WAVEFORM_WAVE_16,
           "state restore preserves LFO1 Wave 16");
    expect(patch.lfo[1].waveform == shruthi::LFO_WAVEFORM_WAVE_10,
           "state restore preserves LFO2 Wave 10");
    expect(restored.engineForTests().shruthiPart().lfo_shape_for_tests(0)
               == shruthi::LFO_WAVEFORM_WAVE_16,
           "state restore refreshes live LFO1");
    expect(restored.engineForTests().shruthiPart().lfo_shape_for_tests(1)
               == shruthi::LFO_WAVEFORM_WAVE_10,
           "state restore refreshes live LFO2");
    for (int row = 0; row < shruthi::kModulationMatrixSize; ++row)
    {
        const auto& route = patch.modulation_matrix.modulation[row];
        expect(route.source == (row * 11) % shruthi::kNumModulationSources,
               "all matrix sources survive state restore");
        expect(route.destination == (row * 13) % shruthi::kNumModulationDestinations,
               "all matrix destinations survive state restore");
        expect(route.amount == amounts[static_cast<size_t>(row % amounts.size())],
               "negative and positive matrix amounts survive state restore");
    }
}

void testBulkPublicationKeepsPreviousEngineState()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000, 128);
    const auto destination = captureState(processor);
    const auto establishPrevious = [&] {
        setInt(processor, swaraxt::IDs::osc1Shape, shruthi::WAVEFORM_FM);
        setInt(processor, swaraxt::IDs::env2Release, 100);
        setInt(processor, swaraxt::IDs::mixBalance, 106);
        processControlState(processor);
    };
    struct Probe final : juce::AudioProcessorValueTreeState::Listener {
        explicit Probe(SwaraXtAudioProcessor& p) : processor(p) {}
        void parameterChanged(const juce::String&, float) override
        {
            // Place audio callbacks deterministically at intermediate APVTS
            // writes, rather than depending on a thread scheduling accident.
            processor.processBlock(buffer, midi);
            const auto& patch = processor.engineForTests().shruthiPart().patch();
            ++callbacks;
            expect(patch.osc[0].shape == shruthi::WAVEFORM_FM
                       && patch.env[1].release == 100 && patch.mix_balance == 53,
                   "audio retains complete previous patch during bulk publication");
        }
        SwaraXtAudioProcessor& processor;
        juce::AudioBuffer<float> buffer { 2, 1 };
        juce::MidiBuffer midi;
        int callbacks = 0;
    } probe(processor);
    const auto listen = [&](bool enabled) {
        for (const auto* id : {swaraxt::IDs::osc1Shape, swaraxt::IDs::env2Release, swaraxt::IDs::mixBalance})
            if (enabled) processor.getApvts().addParameterListener(id, &probe);
            else processor.getApvts().removeParameterListener(id, &probe);
    };
    establishPrevious(); listen(true);
    processor.setCurrentProgram(1);
    listen(false);
    processControlState(processor);
    expect(processor.engineForTests().shruthiPart().patch().osc[0].shape == shruthi::WAVEFORM_SQUARE,
           "completed factory publication reaches engine on next callback");
    establishPrevious(); listen(true);
    restoreState(processor, destination);
    listen(false);
    processControlState(processor);
    expect(processor.engineForTests().shruthiPart().patch().env[1].release != 100,
           "completed session publication reaches engine on next callback");
    expect(probe.callbacks >= 6, "factory and session intermediate writes exercised");
    std::printf("Bulk publication: %d intermediate audio callbacks retained previous patch\n", probe.callbacks);
}

void testHostSaveDuringBulkPublicationMatchesPreviousState()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 128);
    setInt(processor, swaraxt::IDs::osc1Shape, shruthi::WAVEFORM_FM);
    setInt(processor, swaraxt::IDs::env2Release, 100);
    setInt(processor, swaraxt::IDs::mixBalance, 106);
    const auto before = captureState(processor);
    const int programBefore = processor.getCurrentProgram();

    struct Probe final : juce::AudioProcessorValueTreeState::Listener {
        explicit Probe(SwaraXtAudioProcessor& p) : processor(p) {}
        void parameterChanged(const juce::String&, float) override
        {
            if (captured)
                return;
            captured = true;
            mid = captureState(processor);
        }
        SwaraXtAudioProcessor& processor;
        juce::MemoryBlock mid;
        bool captured = false;
    } probe(processor);

    processor.getApvts().addParameterListener(swaraxt::IDs::osc1Shape, &probe);
    processor.setCurrentProgram(1);
    processor.getApvts().removeParameterListener(swaraxt::IDs::osc1Shape, &probe);

    expect(probe.captured, "factory load notifies a parameter listener");
    expect(probe.mid.getSize() > 0, "host save during factory load returns a state");
    SwaraXtAudioProcessor previous;
    SwaraXtAudioProcessor during;
    restoreState(previous, before);
    restoreState(during, probe.mid);
    expect(maxParameterDifference(previous, during) == 0.0f,
           "host save during factory load matches the previous complete preset");
    expect(previous.getCurrentProgram() == during.getCurrentProgram(),
           "host save during factory load keeps the previous program");
    expect(during.getCurrentProgram() == programBefore,
           "mid-load snapshot is not the destination program");
    expect(processor.getCurrentProgram() == 1, "factory load still finishes on the destination program");
    const auto after = captureState(processor);
    SwaraXtAudioProcessor finished;
    restoreState(finished, after);
    expect(maxParameterDifference(finished, during) > 0.0f,
           "completed factory load is distinct from the mid-load snapshot");
}

}  // namespace

int main(int argc, char* argv[])
{
    juce::ignoreUnused(argc, argv);
    juce::ScopedJuceInitialiser_GUI juceInit;

    testMalformedStatePreservesParameters();
    testProcessorOnlyRestore();
    testHostProgramReassertDoesNotReload();
    testEditorOpenAfterRestore();
    testRepeatedEditorOpenClose();
    testExplicitPresetSelectionAfterPrepare();
    testMultiplePresetRoundtrips();
    testCustomizedFactoryPresetRestore();
    testAudioEquivalence();
    testFilterSelectionRoundtrip();
    testFilterQualityDefaultAndStateLifecycle();
    testFilterQualityOwnership();
    testLfoPresetSwitchAndMatrixRoundtrip();
    testBulkPublicationKeepsPreviousEngineState();
    testHostSaveDuringBulkPublicationMatchesPreviousState();

    if (failures == 0)
    {
        std::printf("PASS: preset state restore regression\n");
        return 0;
    }

    std::printf("FAILURES: %d\n", failures);
    return 1;
}
