// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
// Exercises MainPanel ENV/LFO layout indexes after explicit size_t conversions.

#include <JuceHeader.h>

#include "Plugin/PluginEditor.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"

#include <cstdio>

namespace {

int gFailures = 0;

void expect(bool ok, const char* name)
{
    if (! ok)
    {
        std::printf("FAIL: %s\n", name);
        ++gFailures;
        return;
    }
    std::printf("PASS: %s\n", name);
}

bool hasPositiveArea(const juce::Component& c)
{
    return c.getWidth() > 0 && c.getHeight() > 0;
}

void checkLayout(SwaraXtAudioProcessorEditor& editor, const char* label)
{
    editor.resized();
    char name[128];
    auto named = [&](const char* check) {
        std::snprintf(name, sizeof(name), "%s: %s", label, check);
        return name;
    };

    expect(hasPositiveArea(editor.envelopeKnobForTests(0)), named("env first index"));
    expect(hasPositiveArea(editor.envelopeKnobForTests(7)), named("env last index"));
    bool allEnv = true;
    for (int i = 0; i < 8; ++i)
        allEnv = allEnv && hasPositiveArea(editor.envelopeKnobForTests(i));
    expect(allEnv, named("env ADSR 0..7"));

    for (int bank = 0; bank < 2; ++bank)
    {
        char wave[64], retrig[64], sync[64], division[64], rate[64], attack[64];
        std::snprintf(wave, sizeof(wave), "lfo%d wave", bank + 1);
        std::snprintf(retrig, sizeof(retrig), "lfo%d retrig", bank + 1);
        std::snprintf(sync, sizeof(sync), "lfo%d sync", bank + 1);
        std::snprintf(division, sizeof(division), "lfo%d division", bank + 1);
        std::snprintf(rate, sizeof(rate), "lfo%d rate", bank + 1);
        std::snprintf(attack, sizeof(attack), "lfo%d attack", bank + 1);
        expect(hasPositiveArea(editor.lfoWaveComboForTests(bank)), named(wave));
        expect(hasPositiveArea(editor.lfoRetrigComboForTests(bank)), named(retrig));
        expect(hasPositiveArea(editor.lfoSyncComboForTests(bank)), named(sync));
        expect(hasPositiveArea(editor.lfoDivisionComboForTests(bank)), named(division));
        expect(hasPositiveArea(editor.lfoRateKnobForTests(bank)), named(rate));
        expect(hasPositiveArea(editor.lfoAttackKnobForTests(bank)), named(attack));
    }
    expect(hasPositiveArea(editor.filterKeyTrackForTests()), named("filter key adjacent"));
    auto& panel = editor.mainPanelForTests();
    const auto& model = panel.filterModelForTests();
    const auto& quality = panel.filterQualityForTests();
    const auto& qualifier = panel.filterQualityLabelForTests();
    const auto& details = panel.dualSvfViewButtonForTests();
    expect(hasPositiveArea(quality) && !quality.getBounds().intersects(model.getBounds())
        && !quality.getBounds().intersects(qualifier.getBounds())
        && !quality.getBounds().intersects(details.getBounds())
        && !model.getBounds().intersects(qualifier.getBounds()),
        named("filter model, quality and details share the header without overlap"));
    auto& oscillator = panel.oscillatorForTests(0);
    const auto* hd = oscillator.findChildWithID(swaraxt::IDs::synthesisHd);
    expect(hd != nullptr && hd->isVisible() && oscillator.getLocalBounds().contains(hd->getBounds())
        && hd->getBottom() <= 22 && hd->getX() >= oscillator.getWidth() / 2,
        named("HD fits within the OSC 1 header"));
    expect(editor.mainPanelForTests().oscillatorForTests(1).findChildWithID(swaraxt::IDs::synthesisHd) == nullptr,
           named("OSC 2 has no duplicate HD control"));
}

void captureIntegrationViews(SwaraXtAudioProcessorEditor& editor, SwaraXtAudioProcessor& processor)
{
    using namespace swaraxt::ui;
    const auto path = juce::SystemStats::getEnvironmentVariable("SWARAXT_INTEGRATION_GUI_OUTPUT", {});
    if (path.isEmpty())
        return;
    const juce::File directory(path);
    expect(directory.createDirectory().wasOk(), "external GUI evidence directory");
    const auto snapshot = [&](const juce::String& name, float scale = 1.0f) {
        const auto image = editor.createComponentSnapshot(editor.getLocalBounds(), true, scale);
        auto stream = directory.getChildFile(name + ".png").createOutputStream();
        expect(image.isValid() && stream != nullptr && juce::PNGImageFormat().writeImageToStream(image, *stream),
               "native editor render saved");
    };
    auto& main = editor.mainPanelForTests();
    auto* hd = processor.getApvts().getParameter(swaraxt::IDs::synthesisHd);
    auto* fx = processor.getApvts().getParameter(swaraxt::IDs::dspFxProgram);
    for (auto skin : { SkinId::pastel, SkinId::midnightGold, SkinId::neonCobalt, SkinId::jungle, SkinId::rossocorsa })
        for (auto size : { GuiSize::small, GuiSize::medium, GuiSize::large })
        {
            editor.setSkinForTests(skin);
            editor.setGuiSizeForTests(size);
            main.setDualSvfView(false);
            editor.setModuleViewsForTests(false, false);
            editor.setBoardEditorViewForTests(false);
            processor.setFilterSelection({});
            editor.refreshExperimentalSvfForTests();
            const auto name = juce::String(static_cast<int>(skin)) + "-" + juce::String(static_cast<int>(size));
            hd->setValueNotifyingHost(0.0f);
            snapshot(name + "-classic-original");
            hd->setValueNotifyingHost(1.0f);
            snapshot(name + "-classic-hd");
            processor.setFilterSelection({true, swaraxt::ShruthiSvfDualRouting::parallel,
                swaraxt::ShruthiSvf2pMode::lowPass, swaraxt::ShruthiSvf2pMode::bandPass,
                swaraxt::ShruthiSvfSection2Control::relative, 70, 32});
            main.setDualSvfView(true);
            snapshot(name + "-dual-hd");
            main.setDualSvfView(false);
            editor.setModuleViewsForTests(false, true);
            snapshot(name + "-sequencer");
            editor.setModuleViewsForTests(false, false);
            fx->setValueNotifyingHost(fx->convertTo0to1(15));
            editor.setBoardEditorViewForTests(true);
            snapshot(name + "-fx-looper");
        }

    expect(SkinColourOverride::file().replaceWithText("knob_active = #a2edbc\ndisplay_background = #11211c\n"),
           "write isolated custom colour fixture");
    editor.setSkinForTests(SkinId::jungle);
    editor.setDecorationForTests(DecorationId::pcbTrace);
    editor.setManufacturerMarkForTests(ManufacturerMark::stone);
    expect(SkinColourOverride::active(), "custom palette active");
    snapshot("custom-colours-decoration-mark-2x", 2.0f);
    SkinColourOverride::clear();
}

}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 64);
    SwaraXtAudioProcessorEditor editor(processor);
    editor.setVisible(true);

    auto* hd = dynamic_cast<juce::TextButton*>(
        editor.mainPanelForTests().oscillatorForTests(0).findChildWithID(swaraxt::IDs::synthesisHd));
    auto* synthesis = processor.getApvts().getParameter(swaraxt::IDs::synthesisHd);
    if (hd != nullptr && synthesis != nullptr)
    {
        synthesis->setValueNotifyingHost(1.0f);
        expect(hd->getToggleState(), "new HD control reflects admitted parameter");
        hd->setToggleState(false, juce::sendNotificationSync);
        expect(synthesis->getValue() == 0.0f, "HD control still uses the original parameter attachment");
    }
    checkLayout(editor, "default");
    editor.setGuiSizeForTests(swaraxt::ui::GuiSize::small);
    checkLayout(editor, "small");
    editor.setGuiSizeForTests(swaraxt::ui::GuiSize::large);
    checkLayout(editor, "large");
    editor.setModuleViewsForTests(false, true);
    checkLayout(editor, "sequencer");
    editor.setModuleViewsForTests(false, false);
    checkLayout(editor, "synth");
    editor.setSkinForTests(swaraxt::ui::SkinId::pastel);
    checkLayout(editor, "skin");

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    checkLayout(editor, "restore");

    captureIntegrationViews(editor, processor);
    std::printf("GUI index layout failures=%d\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}
