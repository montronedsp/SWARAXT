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

void click(juce::Button& button)
{
    const auto centre = button.getLocalBounds().getCentre().toFloat();
    const auto now = juce::Time::getCurrentTime();
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto event = [&](juce::ModifierKeys modifiers) {
        return juce::MouseEvent(source, centre, modifiers, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                &button, &button, now, centre, now, 1, false);
    };
    static_cast<juce::Component&>(button).mouseDown(event(juce::ModifierKeys::leftButtonModifier));
    static_cast<juce::Component&>(button).mouseUp(event({}));
}

#if JUCE_WINDOWS || JUCE_MAC
void checkStartupShowcase(bool closeEarly, bool excluded, juce::AudioProcessor::WrapperType wrapperType)
{
    using Clock = std::chrono::steady_clock;
    const auto overlay = [](SwaraXtAudioProcessorEditor& editor) {
        return editor.findChildWithID("swara-xt-pro-showcase");
    };
    const auto open = [](SwaraXtAudioProcessorEditor& editor) {
        editor.addToDesktop(juce::ComponentPeer::windowIsTemporary);
        editor.setVisible(true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    };
    const auto newProcessor = [wrapperType] {
        juce::AudioProcessor::setTypeOfNextNewPlugin(wrapperType);
        auto processor = std::make_unique<SwaraXtAudioProcessor>();
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
        return processor;
    };

    auto processor = newProcessor();
    processor->prepareToPlay(48000.0, 64);
    {
        SwaraXtAudioProcessorEditor headless(*processor);
        headless.setVisible(true);
        expect(overlay(headless) == nullptr, "Unattached editor has no startup overlay");
    }
    {
        processor->setNonRealtime(true);
        SwaraXtAudioProcessorEditor offline(*processor);
        open(offline);
        expect(overlay(offline) == nullptr, "Offline editor has no startup overlay");
        processor->setNonRealtime(false);
    }
    const auto opened = Clock::now();
    auto editor = std::make_unique<SwaraXtAudioProcessorEditor>(*processor);
    editor->setSkinForTests(swaraxt::ui::SkinId::midnightGold);
    editor->setGuiSizeForTests(swaraxt::ui::GuiSize::large);
    open(*editor);
    auto* panel = overlay(*editor);
    if (excluded)
    {
        expect(panel == nullptr, "Validator and scanner processes never display the showcase");
        return;
    }
    expect(panel != nullptr && panel->isVisible(), "First interactive editor shows the showcase");
    if (panel == nullptr)
        return;

    auto* discover = dynamic_cast<juce::TextButton*>(panel->findChildWithID("discover-swara-xt-pro"));
    auto* proceed = dynamic_cast<juce::TextButton*>(panel->findChildWithID("continue-to-swara-xt"));
    expect(discover != nullptr && discover->isEnabled(), "Discover is available immediately");
    expect(proceed != nullptr && !proceed->isEnabled() && proceed->getButtonText().startsWith("CONTINUE IN 3"),
           "Continue starts disabled with three seconds remaining");
    if (proceed == nullptr)
        return;

    auto anotherProcessor = newProcessor();
    SwaraXtAudioProcessorEditor another(*anotherProcessor);
    open(another);
    expect(overlay(another) == nullptr, "A second instance never creates a simultaneous overlay");
    another.setVisible(false);

    if (closeEarly)
    {
        editor.reset();
        SwaraXtAudioProcessorEditor reopened(*processor);
        open(reopened);
        expect(overlay(reopened) == nullptr, "Closing during countdown does not schedule another overlay");
        return;
    }

    auto* synthesis = processor->getApvts().getParameter(swaraxt::IDs::synthesisHd);
    synthesis->setValueNotifyingHost(1.0f);
    juce::AudioBuffer<float> audio(2, 64);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 0);
    float peak = 0.0f;
    for (int i = 0; i < 80; ++i)
    {
        audio.clear();
        processor->processBlock(audio, midi);
        peak = std::max(peak, audio.getMagnitude(0, audio.getNumSamples()));
        midi.clear();
    }
    expect(peak > 0.0f && editor->mainPanelForTests().synthesisButtonForTests().getToggleState(),
           "Audio, MIDI and host parameter synchronization continue beneath the showcase");
    expect(!editor->mainPanelForTests().isEnabled(), "Background controls cannot be activated with the keyboard");

    auto& messages = *juce::MessageManager::getInstance();
    const auto limit = opened + std::chrono::seconds(6);
    while (!proceed->isEnabled() && Clock::now() < limit)
        messages.runDispatchLoopUntil(20);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - opened);
    std::printf("Startup continue enabled after %lld ms from editor construction\n", static_cast<long long>(elapsed.count()));
    expect(proceed->isEnabled() && elapsed >= std::chrono::seconds(3)
               && proceed->getButtonText() == "CONTINUE TO SWARA XT",
           "Only elapsed time enables Continue");
    const auto path = juce::SystemStats::getEnvironmentVariable("SWARAXT_STARTUP_IMAGE", {});
    if (path.isNotEmpty())
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 2.0f);
        auto stream = juce::File(path).createOutputStream();
        expect(image.isValid() && stream != nullptr && juce::PNGImageFormat().writeImageToStream(image, *stream),
               "Native startup showcase snapshot saved");
    }
    click(*proceed);
    expect(!panel->isVisible() && editor->mainPanelForTests().isEnabled(), "Continue returns control to the instrument");
    editor.reset();
    SwaraXtAudioProcessorEditor reopened(*processor);
    open(reopened);
    expect(overlay(reopened) == nullptr, "Closing and reopening in the host process does not repeat the countdown");
}
#endif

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
    // The bottom controls and both pairs of displays share a baseline in the two side columns.
    const auto traceRow = [&](juce::Component& knob, bool lfo)
    {
        juce::Rectangle<int> row;
        int count = 0;
        for (auto* child : knob.getParentComponent()->getChildren())
        {
            if (lfo ? dynamic_cast<swaraxt::ui::LfoTrace*>(child) == nullptr
                    : dynamic_cast<swaraxt::ui::EnvelopeTrace*>(child) == nullptr)
                continue;
            const auto bounds = child->getBounds();
            expect(!bounds.isEmpty() && bounds.getY() >= knob.getBottom() + 8,
                   named("display clears the lower value boxes"));
            expect(row.isEmpty() || (row.getY() == bounds.getY() && row.getHeight() == bounds.getHeight()
                                     && !row.intersects(bounds)), named("paired displays fit side by side"));
            row = row.getUnion(bounds);
            ++count;
        }
        expect(count == 2, named("both modulation displays present"));
        return editor.getLocalArea(knob.getParentComponent(), row);
    };
    const auto lfoRow = traceRow(editor.lfoRateKnobForTests(1), true);
    const auto envRow = traceRow(editor.envelopeKnobForTests(7), false);
    expect(lfoRow.getY() == envRow.getY() && lfoRow.getBottom() == envRow.getBottom(),
           named("LFO and ADSR traces align"));
    for (int bank = 0; bank < 2; ++bank)
    {
        const auto& wave = editor.lfoWaveComboForTests(bank);
        const auto& timing = editor.lfoSyncComboForTests(bank);
        expect(wave.getY() >= swaraxt::ui::Layout::selectorLabelHeight + 2
               && wave.getParentComponent()->getBottom() < timing.getParentComponent()->getY()
               && timing.getParentComponent()->getBottom() == editor.lfoRateKnobForTests(bank).getBottom(),
               named("LFO waveform, timing and value boxes have distinct rows"));
    }
    expect(hasPositiveArea(editor.filterKeyTrackForTests()), named("filter key adjacent"));
    auto& panel = editor.mainPanelForTests();
    auto& quality = panel.filterQualityForTests();
    auto& ultra = panel.filterUltraForTests();
    auto& qualifier = panel.filterQualityLabelForTests();
    auto& engine = panel.synthesisForTests();
    const auto* global = engine.getParentComponent();
    const auto& keyTrack = panel.filterKeyTrackForTests();
    auto* filterBody = keyTrack.getParentComponent();
    expect(filterBody != nullptr && filterBody->getNumChildComponents() == 5,
           named("Filter contains exactly the five circuit controls"));
    if (filterBody != nullptr)
    {
        juce::Rectangle<int> occupied;
        for (auto* child : filterBody->getChildren())
        {
            expect(dynamic_cast<swaraxt::ui::SwaraXtKnob*>(child) != nullptr && child->isVisible()
                       && hasPositiveArea(*child) && filterBody->getLocalBounds().contains(child->getBounds())
                       && !occupied.intersects(child->getBounds())
                       && child->getY() == keyTrack.getY() && child->getBottom() == keyTrack.getBottom(),
                   named("Filter knobs use an aligned row without overlap"));
            occupied = occupied.getUnion(child->getBounds());
        }
    }
    expect(hasPositiveArea(quality) && hasPositiveArea(engine) && global != nullptr
           && global == quality.getParentComponent()
           && global->getLocalBounds().contains(engine.getBounds())
           && global->getLocalBounds().contains(quality.getBounds())
           && !quality.getBounds().intersects(engine.getBounds())
           && !quality.getBounds().intersects(qualifier.getBounds())
           && quality.getY() > engine.getBottom(),
           named("Global engine and quality controls fit without overlap"));
    expect(ultra.isVisible() && ultra.getParentComponent() == global
           && global->getLocalBounds().contains(ultra.getBounds())
           && ultra.getY() > quality.getBottom() && ultra.getX() == quality.getX()
           && ultra.getWidth() == quality.getWidth() && ultra.getHeight() == quality.getHeight(),
           named("Ultra is an independent row below quality"));
    const auto labelFont = qualifier.getLookAndFeel().getLabelFont(qualifier);
    expect(juce::GlyphArrangement::getStringWidthInt(labelFont, qualifier.getText()) <= qualifier.getWidth(),
           named("quality label fits for the selected filter model"));
    const auto fits = [](juce::TextButton& button, const juce::String& text)
    {
        const auto font = button.getLookAndFeel().getTextButtonFont(button, button.getHeight());
        return juce::GlyphArrangement::getStringWidthInt(font, text) <= button.getWidth() - 6;
    };
    auto& voice = panel.voiceForTests();
    auto& tuning = panel.inputTuningForTests();
    const auto voiceArea = global->getLocalArea(&voice, voice.getLocalBounds());
    const auto tuningArea = global->getLocalArea(&tuning, tuning.getLocalBounds());
    expect(voice.isVisible() && tuning.isVisible()
           && !panel.legatoComboForTests().isVisible() && !panel.inputTuneBoxForTests().isVisible()
           && voiceArea.getX() == engine.getX() && voiceArea.getWidth() == engine.getWidth()
           && tuningArea.getX() == quality.getX() && tuningArea.getWidth() == quality.getWidth()
           && voiceArea.getBottom() < tuningArea.getY() && tuningArea.getBottom() < engine.getY()
           && voiceArea.getHeight() <= 16 && tuningArea.getHeight() == voiceArea.getHeight()
           && engine.getHeight() == voiceArea.getHeight() && quality.getHeight() == voiceArea.getHeight()
           && qualifier.getRight() <= quality.getX(),
           named("Global settings use aligned compact rows with separate labels"));
    for (auto* strip : { &voice, &tuning })
        for (int i = 0; i < (strip == &voice ? 2 : 3); ++i)
        {
            auto& option = strip->buttonForTests(i);
            expect(fits(option, option.getButtonText()), named("voice and input labels fit"));
        }
    for (int i = 0; i < 2; ++i)
    {
        auto& option = engine.buttonForTests(i);
        expect(fits(option, option.getButtonText()), named("both engine labels fit"));
    }
    for (int i = 0; i < 3; ++i)
    {
        auto& option = quality.buttonForTests(i);
        expect(fits(option, option.getButtonText()), named("quality label fits"));
    }
    for (int osc : {0, 1})
        expect(panel.oscillatorForTests(osc).findChildWithID(swaraxt::IDs::synthesisHd) == nullptr,
               named("no oscillator-local engine control"));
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
            editor.setModuleViewsForTests(false, false);
            editor.setBoardEditorViewForTests(false);
            editor.refreshFilterQualityForTests();
            const auto name = juce::String(static_cast<int>(skin)) + "-" + juce::String(static_cast<int>(size));
            hd->setValueNotifyingHost(0.0f);
            snapshot(name + "-classic-original");
            hd->setValueNotifyingHost(1.0f);
            snapshot(name + "-classic-hd");
            for (auto id : DecorationRegistry::all)
            {
                editor.setDecorationForTests(id);
                snapshot(name + "-" + DecorationRegistry::get(id).stableId, 2.0f);
            }
            editor.setDecorationForTests(DecorationId::braid);
            editor.setModuleViewsForTests(false, true);
            snapshot(name + "-sequencer");
            editor.setModuleViewsForTests(false, false);
            fx->setValueNotifyingHost(fx->convertTo0to1(15));
            editor.setBoardEditorViewForTests(true);
            expect(!main.synthesisForTests().isVisible() && !main.filterQualityForTests().isVisible()
                       && !main.filterUltraForTests().isVisible()
                       && !main.voiceForTests().isVisible()
                       && !main.inputTuningForTests().isVisible(),
                   "FX view hides Global selectors");
            snapshot(name + "-fx-looper");
        }

    expect(SkinColourOverride::file().replaceWithText("knob_active = #a2edbc\ndisplay_background = #11211c\n"),
           "write isolated custom colour fixture");
    editor.setSkinForTests(SkinId::jungle);
    editor.setDecorationForTests(DecorationId::pcbTrace);
    expect(editor.manufacturerMarkForTests() != nullptr, "custom colours preserve the wordmark");
    expect(SkinColourOverride::active(), "custom palette active");
    snapshot("custom-colours-decoration-mark-2x", 2.0f);
    SkinColourOverride::clear();
}

}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
#if JUCE_WINDOWS || JUCE_MAC
    if (argc > 1 && juce::String(argv[1]) == "--startup")
    {
        const auto mode = argc > 2 ? juce::String(argv[2]) : juce::String{};
        const auto wrapper = mode == "--au" ? juce::AudioProcessor::wrapperType_AudioUnit
                           : mode == "--standalone" ? juce::AudioProcessor::wrapperType_Standalone
                           : juce::AudioProcessor::wrapperType_VST3;
        checkStartupShowcase(mode == "--close-early", mode == "--expect-excluded", wrapper);
        return gFailures == 0 ? 0 : 1;
    }
#else
    juce::ignoreUnused(argc, argv);
#endif
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 64);
    using namespace swaraxt::ui;
    {
        SwaraXtAudioProcessorEditor freshEditor(processor);
        expect(SkinRegistry::active().id == SkinId::midnightGold, "fresh editor opens in Midnight Gold");
    }
    UiPreferences::save(SkinId::pastel, DecorationId::braid, GuiSize::medium);
    SwaraXtAudioProcessorEditor editor(processor);
    expect(SkinRegistry::active().id == SkinId::pastel, "saved Pastel choice overrides the default");
    editor.setVisible(true);

    auto* hd = &editor.mainPanelForTests().synthesisButtonForTests();
    auto* synthesis = processor.getApvts().getParameter(swaraxt::IDs::synthesisHd);
    if (hd != nullptr && synthesis != nullptr)
    {
        synthesis->setValueNotifyingHost(1.0f);
        expect(hd->getToggleState(), "new HD control reflects admitted parameter");
        hd->setToggleState(false, juce::sendNotificationSync);
        expect(synthesis->getValue() == 0.0f, "HD control still uses the original parameter attachment");
    }
    auto& main = editor.mainPanelForTests();
    auto& ultra = main.filterUltraForTests();
    const auto quality = processor.filterQuality();
    expect(ultra.selectedIndex() == 0, "Ultra is off by default");
    ultra.option(1).setToggleState(true, juce::sendNotificationSync);
    expect(processor.filterUltra() && processor.filterQuality() == quality,
           "Ultra on leaves quality unchanged");
    editor.setBoardEditorViewForTests(true);
    expect(!ultra.isVisible(), "Ultra is hidden in FX view");
    editor.setBoardEditorViewForTests(false);
    expect(ultra.isVisible() && ultra.selectedIndex() == 1, "Ultra survives switching views");
    ultra.option(0).setToggleState(true, juce::sendNotificationSync);
    expect(!processor.filterUltra() && processor.filterQuality() == quality,
           "Ultra off leaves quality unchanged");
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

    for (const auto skin : { SkinId::midnightGold, SkinId::neonCobalt, SkinId::pastel, SkinId::jungle, SkinId::rossocorsa })
        for (const auto size : { GuiSize::small, GuiSize::medium, GuiSize::large })
        {
            editor.setSkinForTests(skin);
            editor.setGuiSizeForTests(size);
            checkLayout(editor, "Classic filter");
        }

    captureIntegrationViews(editor, processor);
    std::printf("GUI index layout failures=%d\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}
