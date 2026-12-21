// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <JuceHeader.h>
#include "Plugin/PluginEditor.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

#if defined(__linux__)
extern "C" void swaraxtBeginAllocationAudit() __attribute__((weak));
extern "C" unsigned long swaraxtEndAllocationAudit() __attribute__((weak));
#endif

namespace {
using Selection = swaraxt::ExperimentalSvfSelection;
using swaraxt::ShruthiSvf2pMode;
using swaraxt::ShruthiSvfDualRouting;
int failures = 0;

void expect(bool ok, const char* message)
{
    if (! ok) { ++failures; std::printf("FAIL: %s\n", message); }
}

void pump(int milliseconds = 2)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil(milliseconds);
}

template <typename Condition>
bool pumpUntil(Condition ready, int timeoutMilliseconds)
{
    const auto deadline = std::chrono::steady_clock::now()
        + std::chrono::milliseconds(timeoutMilliseconds);
    while (! ready() && std::chrono::steady_clock::now() < deadline)
        pump(10);
    return ready();
}

void click(juce::Button& button)
{
    button.triggerClick();
    auto dispatched = std::make_shared<bool>(false);
    juce::MessageManager::callAsync([dispatched] { *dispatched = true; });
    for (int attempt = 0; attempt < 100 && ! *dispatched; ++attempt) pump(10);
    expect(*dispatched, "queued button click dispatched before assertion");
}

bool equal(const Selection& a, const Selection& b)
{
    return Selection::pack(a) == Selection::pack(b);
}

bool finite(const juce::AudioBuffer<float>& buffer)
{
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (! std::isfinite(buffer.getSample(ch, i))) return false;
    return true;
}

void expectPresetSelectorMatches(SwaraXtAudioProcessor& processor, juce::ComboBox& preset,
                                 const char* label)
{
    const auto entries = processor.getPresetEntries();
    const int factory = processor.getNumPrograms();
    expect(static_cast<int>(entries.size()) >= factory, "preset entries include every factory program");
    // ComboBox::getNumItems counts only itemID != 0 entries. Section headings and
    // separators are not counted, so zero user presets makes size == factory.
    expect(preset.getNumItems() == static_cast<int>(entries.size()),
           "preset selector item count matches processor preset entries");
    expect(preset.getNumItems() >= factory, "preset selector lists every factory program");
    for (size_t index = 0; index < entries.size(); ++index)
    {
        const int itemId = static_cast<int>(index) + 1;
        expect(preset.getItemText(static_cast<int>(index)) == entries[index].name,
               "preset selector text matches processor preset entry");
        expect(preset.getItemId(static_cast<int>(index)) == itemId,
               "preset selector IDs are 1-based entry indices");
    }
    if (! entries.empty())
    {
        expect(entries.front().isFactory, "first preset entry is a factory program");
        std::printf("%s: programs=%d entries=%d selector=%d first_factory=\"%s\" first_item=\"%s\" user_dir=\"%s\"\n",
                    label, factory, static_cast<int>(entries.size()), preset.getNumItems(),
                    entries.front().name.toRawUTF8(),
                    preset.getItemText(0).toRawUTF8(),
                    processor.userPresetDirectory().getFullPathName().toRawUTF8());
    }
}

void process(SwaraXtAudioProcessor& processor)
{
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);
    expect(finite(buffer), "real processBlock output finite");
}

// Only read DSP after processing has returned, with no audio worker running.
void checkApplied(SwaraXtAudioProcessor& processor, const Selection& wanted)
{
    const auto& engine = processor.engineForTests();
    // Continuous idle firmware uses the normal bounded bank transition.
    // Six 256-frame callbacks cover the fades, preparation and SRC lookahead.
    for (int block = 0; block < 6 && !equal(engine.appliedFilterSelectionForTests(), wanted); ++block)
        process(processor);
    const auto& dual = engine.experimentalSvfDualForTests();
    expect(dual.routing() == wanted.routing && dual.mode1() == wanted.mode1
        && dual.mode2() == wanted.mode2 && equal(engine.appliedFilterSelectionForTests(), wanted),
        "requested configuration applied within the bounded bank transition");
}

void selectionMatrix()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 256);
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    auto& panel = main.dualSvfPanelForTests();
    expect(! processor.experimentalSvfSelection().enabled, "fresh processor uses Classic");
    expect(main.filterModelForTests().selectedIndex() == 0, "fresh visible selector uses Classic");
    click(main.dualSvfViewButtonForTests());
    expect(panel.isVisible() && !processor.experimentalSvfSelection().enabled,
           "opening SVF setup leaves Classic selected");
    expect(! panel.routingForTests().isEnabled(), "Classic subordinates Dual controls");
    const auto titleFits = [&panel] {
        for (auto* child : panel.getChildren())
            if (auto* label = dynamic_cast<juce::Label*>(child))
                if (label->getText() == panel.requestedTextForTests())
                    return juce::GlyphArrangement::getStringWidthInt(
                        label->getLookAndFeel().getLabelFont(*label), label->getText()) <= label->getWidth();
        return false;
    };
    expect(titleFits(), "Classic guidance fits beside Close");
    click(main.dualSvfViewButtonForTests());
    expect(!panel.isVisible() && !processor.experimentalSvfSelection().enabled,
           "setup toggle closes without switching models");
    click(main.filterModelForTests().option(1));
    expect(titleFits() && !panel.isVisible() && processor.experimentalSvfSelection().enabled,
           "selecting Dual updates the title without opening the panel");
    click(main.dualSvfViewButtonForTests());
    const char* ids[] = { swaraxt::IDs::filterCutoff, swaraxt::IDs::filterResonance,
        swaraxt::IDs::filterEnvDepth, swaraxt::IDs::filterKeyTracking, swaraxt::IDs::filterLfoDepth };
    std::array<float, 5> common {};
    for (size_t i = 0; i < common.size(); ++i)
        common[i] = processor.getApvts().getRawParameterValue(ids[i])->load();
    Selection expected;
    int count = 0;
    for (int enabled = 0; enabled < 2; ++enabled)
        for (int route = 0; route < 3; ++route)
            for (int m1 = 0; m1 < 3; ++m1)
                for (int m2 = 0; m2 < 3; ++m2)
                    {
                        click(main.filterModelForTests().option(1));
                        expected.enabled = true;
                        expect(equal(expected, processor.experimentalSvfSelection()), "enable preserves other fields");
                        click(panel.routingForTests().buttonForTests(route));
                        expected.routing = static_cast<ShruthiSvfDualRouting>(route);
                        expect(equal(expected, processor.experimentalSvfSelection()), "routing changes one field");
                        click(panel.mode1ForTests().buttonForTests(m1));
                        expected.mode1 = static_cast<ShruthiSvf2pMode>(m1);
                        expect(equal(expected, processor.experimentalSvfSelection()), "mode1 changes one field");
                        click(panel.mode2ForTests().buttonForTests(m2));
                        expected.mode2 = static_cast<ShruthiSvf2pMode>(m2);
                        expect(equal(expected, processor.experimentalSvfSelection()), "mode2 changes one field");
                        click(main.filterModelForTests().option(enabled));
                        expected.enabled = enabled != 0;
                        const auto requested = processor.experimentalSvfSelection();
                        expect(equal(expected, requested), "complete requested configuration");
                        expect(equal(Selection::unpack(Selection::pack(requested)), requested), "pack/unpack roundtrip");
                        expect(main.filterModelForTests().selectedIndex() == enabled
                            && panel.routingForTests().selectedIndex() == route
                            && panel.mode1ForTests().selectedIndex() == m1
                            && panel.mode2ForTests().selectedIndex() == m2,
                            "actual GUI selected states match coherent request");
                        expect(panel.requestedTextForTests().contains(enabled ? "DUAL SVF" : "CLASSIC IR3109"),
                               "display identifies requested model");
                        expect(panel.section2TextForTests().contains(route == 0 ? "outside" : "Shared"),
                               "reference routing identifies unused section2");
                        const auto beforeRefresh = Selection::pack(requested);
                        editor.refreshExperimentalSvfForTests();
                        editor.refreshExperimentalSvfForTests();
                        expect(Selection::pack(processor.experimentalSvfSelection()) == beforeRefresh,
                               "refresh does not change published fields");
                        process(processor);
                        checkApplied(processor, expected);
                        ++count;
                    }
    expect(count == 54, "all 54 valid configurations exercised");
    for (size_t i = 0; i < common.size(); ++i)
        expect(common[i] == processor.getApvts().getRawParameterValue(ids[i])->load(), "common filter values preserved");
    const auto menuAction = editor.contextMenuCallbackForTests();
    const auto beforeObsoleteActions = processor.experimentalSvfSelection();
    for (int id : { 600, 601, 610, 611, 612, 620, 621, 622, 630, 631, 632, 640, 641, 650, 651, 652 })
    {
        menuAction(id);
        expect(equal(beforeObsoleteActions, processor.experimentalSvfSelection()),
               "obsolete filter menu IDs cannot change the selection");
    }
    auto* midiChannel = processor.getApvts().getRawParameterValue(swaraxt::IDs::midiChannel);
    const float originalChannel = midiChannel->load();
    for (int id = 400; id <= 416; ++id)
    {
        menuAction(id);
        expect(midiChannel->load() == originalChannel, "retired menu IDs cannot change the host MIDI channel");
    }
    const auto originalQuality = processor.filterQuality();
    for (const auto& item : { std::pair<int, swaraxt::FilterQuality>{ 301, swaraxt::FilterQuality::high },
                             { 302, swaraxt::FilterQuality::normal }, { 303, swaraxt::FilterQuality::eco } })
    {
        menuAction(item.first);
        expect(processor.filterQuality() == item.second, "retained Filter Quality menu action works");
        expect(equal(beforeObsoleteActions, processor.experimentalSvfSelection()),
               "Filter Quality does not change the Dual selection");
    }
    menuAction(originalQuality == swaraxt::FilterQuality::high ? 301
        : originalQuality == swaraxt::FilterQuality::normal ? 302 : 303);
    processor.setExperimentalSvfEnabled(true);
    processor.setExperimentalSvfRouting(swaraxt::ShruthiSvfDualRouting::serial);
    // The editor's 4 Hz timer is asynchronous. Observe its actual publication;
    // one 300 ms dispatch interval can miss a delayed tick under instrumentation.
    const auto started = std::chrono::steady_clock::now();
    const bool synchronized = pumpUntil([&] {
        return main.filterModelForTests().selectedIndex() == 1
            && panel.routingForTests().selectedIndex() == 1;
    }, 5000);
    std::printf("External editor timer: synchronized=%d elapsed_ms=%lld model=%d route=%d\n",
                static_cast<int>(synchronized),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - started).count()),
                main.filterModelForTests().selectedIndex(), panel.routingForTests().selectedIndex());
    expect(synchronized, "existing editor timer reflects external processor request");
    std::printf("Selection matrix: %d configurations, real controls + processBlock\n", count);
}

void calibrationAndPersistence()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 256);
    juce::MemoryBlock classicState;
    processor.getStateInformation(classicState);
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    click(main.filterModelForTests().option(1));
    main.setDualSvfView(true);
    auto& panel = main.dualSvfPanelForTests();
    click(panel.routingForTests().buttonForTests(1));
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(110)), 0);
    processor.processBlock(buffer, midi);
    midi.clear();
    for (int i = 0; i < 24; ++i) processor.processBlock(buffer, midi);
    for (int mode : { 2, 0, 1, 0 })
    {
        const auto before = processor.experimentalSvfSelection();
        const auto& dual = processor.engineForTests().experimentalSvfDualForTests();
        const double bp = dual.section1().lastBpVolts();
        expect(std::abs(bp) > 1.0e-9, "mode update has active filter state");
        click(panel.mode2ForTests().buttonForTests(mode));
        auto expected = before;
        expected.mode2 = static_cast<swaraxt::ShruthiSvf2pMode>(mode);
        expect(equal(expected, processor.experimentalSvfSelection()), "mode 2 changes no other field");
        expect(dual.section1().lastBpVolts() == bp, "GUI publication does not reset or mutate integrators");
        processor.processBlock(buffer, midi);
        checkApplied(processor, expected);
        expect(finite(buffer), "mode change during sustained bass stays finite");
    }
    juce::MemoryBlock dualState;
    processor.getStateInformation(dualState);
    expect(classicState != dualState, "requested Dual selection is serialized");
    const auto beforeRestore = processor.experimentalSvfSelection();
    processor.setStateInformation(classicState.getData(), static_cast<int>(classicState.getSize()));
    expect(equal({}, processor.experimentalSvfSelection()), "Classic host state replaces the previously requested Dual model");
    editor.refreshExperimentalSvfForTests();
    expect(main.filterModelForTests().selectedIndex() == 0, "Classic restore refreshes the open editor");
    processor.setStateInformation(dualState.getData(), static_cast<int>(dualState.getSize()));
    editor.refreshExperimentalSvfForTests();
    expect(main.filterModelForTests().selectedIndex() == 1, "Dual restore refreshes the open editor");
    expect(equal(beforeRestore, processor.experimentalSvfSelection()), "editor sync leaves the restored cohort intact");
    juce::String error;
    expect(processor.loadPresetEntry(processor.getPresetEntries().front(), error)
           && equal({}, processor.experimentalSvfSelection()), "factory browse restores canonical Classic");
    SwaraXtAudioProcessor fresh;
    fresh.setStateInformation(dualState.getData(), static_cast<int>(dualState.getSize()));
    expect(equal(beforeRestore, fresh.experimentalSvfSelection()), "headless restore selects the complete Dual configuration");
    fresh.prepareToPlay(48000, 256);
    process(fresh);
    checkApplied(fresh, beforeRestore);
    std::printf("Calibration + filter persistence: executed\n");
}

juce::Component* findNamed(juce::Component& parent, const juce::String& name)
{
    if (parent.getName() == name) return &parent;
    for (auto* child : parent.getChildren())
        if (auto* match = findNamed(*child, name)) return match;
    return nullptr;
}

void aboutTypography()
{
    using namespace swaraxt::ui;
    SwaraXtLookAndFeel first, second;
    const auto face = first.font(TextRole::aboutBody).getTypefacePtr();
    const auto heading = first.font(TextRole::aboutHeading).getTypefacePtr();
    expect(face != nullptr && heading != nullptr && face != heading
           && face == second.font(TextRole::aboutBody).getTypefacePtr()
           && heading == second.font(TextRole::aboutHeading).getTypefacePtr(),
           "editors share the two distinct embedded faces");
    expect(face != nullptr && face->getName().contains("Adriatica Next")
           && heading != nullptr && heading->getName().contains("Adriatica Next")
           && face->getNominalGlyphForCodepoint(0x00a9).value_or(0) != 0,
           "embedded body font has a copyright glyph");

    SwaraXtAudioProcessor processor;
    SwaraXtAudioProcessorEditor editor(processor);
    editor.addToDesktop(juce::ComponentPeer::windowIsTemporary);
    editor.setVisible(true);
    auto* brand = dynamic_cast<juce::Button*>(findNamed(editor, "MontroneDSP About"));
    expect(brand != nullptr, "brand opens About");
    if (brand == nullptr) return;
    click(*brand);
    auto* panel = findNamed(editor, "About Swara XT");
    expect(panel != nullptr && panel->isShowing(), "real About panel is visible");
    if (panel == nullptr) return;

    const auto copyright = juce::String::fromUTF8("\xc2\xa9 2026 MontroneDSP");
    const auto lines = juce::StringArray::fromLines(panel->getDescription());
    expect(lines.size() == 10 && lines[2] == copyright && lines[2][0] == 0x00a9
           && lines[9] == "Version: " SWARAXT_VERSION_STRING,
           "About preserves copyright and version exactly");
    for (const auto& line : lines)
        expect(juce::GlyphArrangement::getStringWidth(first.font(TextRole::aboutBody), line) < 316.0f,
               "About text fits the full line without truncation");

    for (int scale : { 1, 2 })
    {
        const auto image = panel->createComponentSnapshot(panel->getLocalBounds(), true, static_cast<float>(scale));
        const auto font = first.font(TextRole::aboutBody);
        const auto left = (360.0f - juce::GlyphArrangement::getStringWidth(font, copyright)) * 0.5f;
        const auto width = juce::GlyphArrangement::getStringWidth(font, copyright.substring(0, 1));
        const auto background = image.getPixelAt(20 * scale, 85 * scale);
        int ink = 0;
        for (int y = 79 * scale; y < 96 * scale; ++y)
            for (int x = juce::roundToInt(left * static_cast<float>(scale)); x < juce::roundToInt((left + width) * static_cast<float>(scale)); ++x)
                if (image.getPixelAt(x, y) != background) ++ink;
        expect(image.isValid() && ink > 8 * scale, "copyright glyph has visible ink in About");
        std::printf("About U+00A9 scale=%d ink=%d\n", scale, ink);
        const auto path = juce::SystemStats::getEnvironmentVariable("SWARAXT_INTEGRATION_GUI_OUTPUT", {});
        if (path.isNotEmpty())
        {
            auto out = juce::File(path).getChildFile("about-" + juce::String(scale) + "x.png").createOutputStream();
            expect(out != nullptr && juce::PNGImageFormat().writeImageToStream(image, *out),
                   "save About snapshot");
        }
    }
    auto* close = dynamic_cast<juce::Button*>(findNamed(*panel, "Close"));
    expect(close != nullptr, "About close control");
    if (close != nullptr) click(*close);
    expect(pumpUntil([&] { return findNamed(editor, "About Swara XT") == nullptr; }, 1000),
           "About dismissed before editor teardown");
    editor.removeFromDesktop();
}

void globalSelectors()
{
    SwaraXtAudioProcessor processor;
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    const auto exercise = [&processor](const char* id, swaraxt::ui::SvfSegments& strip, int count)
    {
        auto* parameter = processor.getApvts().getParameter(id);
        const auto value = [&] { return static_cast<int>(parameter->convertFrom0to1(parameter->getValue())); };
        expect(strip.selectedIndex() == value(), "Global choice starts at the attached value");
        for (int i = 0; i < count; ++i)
        {
            const int other = (i + 1) % count;
            parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(other)));
            expect(strip.selectedIndex() == other, "host change reaches the inline selector");
            click(strip.buttonForTests(i));
            expect(strip.selectedIndex() == i && value() == i, "inline choice reaches the existing host parameter");
        }
    };
    exercise(swaraxt::IDs::synthesisHd, main.synthesisForTests(), 2);
    exercise(swaraxt::IDs::perfLegato, main.voiceForTests(), 2);
    exercise(swaraxt::IDs::midiInputTuning, main.inputTuningForTests(), 3);
    juce::MemoryBlock state;
    processor.getStateInformation(state);
    click(main.synthesisForTests().buttonForTests(0));
    click(main.voiceForTests().buttonForTests(0));
    click(main.inputTuningForTests().buttonForTests(0));
    processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    expect(main.synthesisForTests().selectedIndex() == 1 && main.voiceForTests().selectedIndex() == 1
           && main.inputTuningForTests().selectedIndex() == 2,
           "project restore updates synthesis, voice and input tuning together");
}

void qualitySelector()
{
    using Q = swaraxt::FilterQuality;
    SwaraXtAudioProcessor processor;
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    auto& quality = main.filterQualityForTests();
    expect(quality.selectedIndex() == 1, "quality selector reflects the fixture's Normal preference");
    click(quality.buttonForTests(0));
    expect(processor.filterQuality() == Q::eco && quality.selectedIndex() == 0,
           "Global selector changes the requested instance quality");
    editor.contextMenuCallbackForTests()(301);
    expect(processor.filterQuality() == Q::high && quality.selectedIndex() == 2,
           "context menu selection updates the Global selector");
    juce::MemoryBlock project;
    processor.getStateInformation(project);
    click(quality.buttonForTests(1));
    processor.setStateInformation(project.getData(), static_cast<int>(project.getSize()));
    editor.refreshExperimentalSvfForTests();
    expect(quality.selectedIndex() == 2 && swaraxt::ui::UiPreferences::loadFilterQuality() == Q::normal,
           "restored instance quality is visible without replacing the global default");
    processor.setExperimentalSvfEnabled(true);
    editor.refreshExperimentalSvfForTests();
    expect(main.filterQualityLabelForTests().getText() == "CLASSIC QUALITY" && quality.selectedIndex() == 2,
           "Dual keeps the selected quality visible and identifies its Classic ownership");
    click(quality.buttonForTests(0));
    expect(processor.filterQuality() == Q::eco && quality.selectedIndex() == 0,
           "quality remains selectable while Dual owns the DSP");
    processor.selectFilterQuality(Q::normal);
}

void concurrentProcessing()
{
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 256);
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    click(main.filterModelForTests().option(1));
    main.setDualSvfView(true);
    std::atomic<int> bad { 0 }, blocks { 0 };
    std::atomic<bool> start { false };
    std::thread audio([&] {
        juce::AudioBuffer<float> buffer(2, 256);
        juce::MidiBuffer midi;
        midi.ensureSize(128);
        const char* automationIds[] = { swaraxt::IDs::filterCutoff, swaraxt::IDs::filterResonance,
            swaraxt::IDs::filterEnvDepth, swaraxt::IDs::filterKeyTracking, swaraxt::IDs::filterLfoDepth,
            swaraxt::IDs::mixBalance };
        std::array<juce::RangedAudioParameter*, 6> automation {};
        for (size_t i = 0; i < automation.size(); ++i)
            automation[i] = processor.getApvts().getParameter(automationIds[i]);
        while (! start.load(std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < 1200; ++i)
        {
            midi.clear();
            if (i == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(110)), 0);
            for (size_t parameter = 0; parameter < automation.size(); ++parameter)
                automation[parameter]->setValueNotifyingHost(static_cast<float>((i * (static_cast<int>(parameter) + 3)) % 101) / 100.0f);
            processor.processBlock(buffer, midi);
            if (! finite(buffer)) ++bad;
            const auto s = processor.experimentalSvfSelection();
            if (static_cast<int>(s.routing) > 2 || static_cast<int>(s.mode1) > 2
                || static_cast<int>(s.mode2) > 2) ++bad;
            ++blocks;
        }
    });
    std::thread writer([&] {
        while (! start.load(std::memory_order_acquire)) std::this_thread::yield();
        for (int i = 0; i < 12000; ++i)
        {
            processor.setExperimentalSvfMode2(static_cast<ShruthiSvf2pMode>(i % 3));
            processor.setExperimentalSvfRouting(static_cast<ShruthiSvfDualRouting>(i % 3));
        }
    });
    start.store(true, std::memory_order_release);
    for (int i = 0; i < 90; ++i)
    {
        auto& panel = main.dualSvfPanelForTests();
        click(main.filterModelForTests().option(1));
        click(panel.routingForTests().buttonForTests(i % 3));
        click(panel.mode1ForTests().buttonForTests(i % 3));
        click(panel.mode2ForTests().buttonForTests(i % 3));
        click(main.filterModelForTests().option(i % 2));
        if (i % 10 == 0)
        {
            main.setDualSvfView(false);
            editor.setGuiSizeForTests(i % 20 == 0 ? swaraxt::ui::GuiSize::small : swaraxt::ui::GuiSize::large);
            main.setDualSvfView(true);
        }
    }
    writer.join();
    audio.join();
    expect(bad.load() == 0 && blocks.load() == 1200, "actual GUI + second publisher concurrent with 1200 processBlocks");
    process(processor);
    checkApplied(processor, processor.experimentalSvfSelection());
    std::printf("Concurrent GUI/control processing: %d blocks, 7200 host parameter updates, bad=%d\n", blocks.load(), bad.load());
}

void coherentPublication()
{
    swaraxt::ExperimentalSvfControl control;
    Selection a, b;
    a.enabled = true;
    a.routing = ShruthiSvfDualRouting::serial;
    a.mode1 = ShruthiSvf2pMode::bandPass;
    a.mode2 = ShruthiSvf2pMode::highPass;
    b.routing = ShruthiSvfDualRouting::parallel;
    b.mode1 = ShruthiSvf2pMode::highPass;
    b.mode2 = ShruthiSvf2pMode::bandPass;
    control.request(a);
    std::atomic<int> bad { 0 };
    std::thread reader([&] {
        swaraxt::ShruthiSvfDual dual;
        dual.prepare(swaraxt::ShruthiSvf2pControl::kNativeRate);
        bool enabled = false;
        for (int i = 0; i < 40000; ++i)
        {
            const auto s = control.selection();
            if (! equal(s, a) && ! equal(s, b)) ++bad;
            control.applyOnAudioThread(dual, enabled);
            if (! std::isfinite(dual.process(0.2f, 0.7f))) ++bad;
        }
    });
    for (int i = 0; i < 40000; ++i) control.request(i % 2 == 0 ? b : a);
    reader.join();
    expect(bad.load() == 0, "correlated packed requests never tear while audio applies and renders");
    std::thread modes([&] {
        for (int i = 0; i < 10000; ++i)
            control.patch([](Selection& s) { s.mode1 = ShruthiSvf2pMode::highPass; s.mode2 = ShruthiSvf2pMode::bandPass; });
    });
    std::thread topology([&] {
        for (int i = 0; i < 10000; ++i)
            control.patch([](Selection& s) { s.enabled = true; s.routing = ShruthiSvfDualRouting::parallel; });
    });
    modes.join();
    topology.join();
    auto expected = b;
    expected.enabled = true;
    expect(equal(control.selection(), expected), "CAS patches from independent writers preserve all final fields");
    std::printf("Packed publication: 40000 correlated reads/applies + two CAS writers\n");
}

void allocationAudit()
{
#if defined(__linux__)
    // Optional external malloc interposer; sanitizer runs retain their own interceptors.
    if (swaraxtBeginAllocationAudit == nullptr || swaraxtEndAllocationAudit == nullptr)
    {
        std::printf("Audio heap audit: external interposer not loaded\n");
        return;
    }
    swaraxtBeginAllocationAudit();
    auto* proof = static_cast<char*>(std::malloc(17));
    if (proof != nullptr) *static_cast<volatile char*>(proof) = 1;
    const auto probeCount = swaraxtEndAllocationAudit();
    std::free(proof);
    expect(probeCount > 0, "external heap audit detects a deliberate allocation");
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 256);
    SwaraXtAudioProcessorEditor editor(processor);
    auto& main = editor.mainPanelForTests();
    main.setDualSvfView(true);
    click(main.filterModelForTests().option(1));
    const int latency = processor.getLatencySamples();
    auto* resonance = processor.getApvts().getParameter(swaraxt::IDs::filterResonance);
    resonance->setValueNotifyingHost(1.0f);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    midi.ensureSize(128);
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(110)), 0);
    processor.processBlock(buffer, midi);
    midi.clear();
    unsigned long allocations = 0;
    for (int i = 0; i < 180; ++i)
    {
        auto& panel = main.dualSvfPanelForTests();
        click(panel.routingForTests().buttonForTests(i % 3));
        click(panel.mode1ForTests().buttonForTests((i / 3) % 3));
        click(panel.mode2ForTests().buttonForTests((i / 9) % 3));
        processor.getApvts().getParameter(swaraxt::IDs::filterCutoff)->setValueNotifyingHost(static_cast<float>(i % 101) / 100.0f);
        processor.getApvts().getParameter(swaraxt::IDs::filterEnvDepth)->setValueNotifyingHost(static_cast<float>((i * 3) % 101) / 100.0f);
        swaraxtBeginAllocationAudit();
        processor.processBlock(buffer, midi);
        allocations += swaraxtEndAllocationAudit();
        expect(finite(buffer), "maximum-resonance switching remains finite");
    }
    expect(allocations == 0, "zero interposed heap allocations in real audio callback during switching");
    expect(processor.getLatencySamples() == latency, "GUI changes preserve host latency");
    std::printf("Audio heap audit: probe=%lu, 180 switched processBlocks, allocations=%lu, latency=%d\n", probeCount, allocations, latency);
#endif
}

void presetSelectorPopulation()
{
    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("swara-dual-svf-presets-" + juce::Uuid().toString());
    expect(root.createDirectory().wasOk(), "isolated preset directory is created");
    const auto empty = root.getChildFile("empty");
    const auto populated = root.getChildFile("populated");
    expect(empty.createDirectory().wasOk() && populated.createDirectory().wasOk(),
           "empty and populated preset directories are created");

    {
        SwaraXtAudioProcessor processor;
        processor.setUserPresetDirectoryForTests(empty);
        SwaraXtAudioProcessorEditor editor(processor);
        auto& preset = editor.presetSelectorForTests();
        expect(processor.getPresetEntries().size() == static_cast<size_t>(processor.getNumPrograms()),
               "clean CI state has factory presets only");
        expectPresetSelectorMatches(processor, preset, "empty-user-dir");
        preset.showPopup();
        expect(preset.isPopupActive(), "preset popup opens with only factory presets");
        juce::PopupMenu::dismissAllActiveMenus();
        expect(pumpUntil([&] { return ! preset.isPopupActive(); }, 1000),
               "factory-only preset popup dismisses");
    }

    {
        SwaraXtAudioProcessor writer;
        writer.setUserPresetDirectoryForTests(populated);
        juce::String error;
        expect(writer.saveUserPreset("Alpha", false, error), "first user preset is saved");
        expect(writer.saveUserPreset("Beta", false, error), "second user preset is saved");
        expect(writer.saveUserPreset("Gamma", false, error), "third user preset is saved");
        expect(populated.getNumberOfChildFiles(juce::File::findFiles, "*.swaraxtpreset") == 3,
               "populated directory contains three user preset files");

        SwaraXtAudioProcessor processor;
        processor.setUserPresetDirectoryForTests(populated);
        SwaraXtAudioProcessorEditor editor(processor);
        auto& preset = editor.presetSelectorForTests();
        expect(static_cast<int>(processor.getPresetEntries().size())
                   == processor.getNumPrograms() + 3,
               "user presets appear after factory programs");
        expectPresetSelectorMatches(processor, preset, "populated-user-dir");
        preset.showPopup();
        expect(preset.isPopupActive(), "preset popup opens with user presets present");
    }

    expect(root.deleteRecursively(), "isolated preset test directory is removed");
}

void layoutAndLifetime()
{
    const auto presetRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("swara-dual-svf-lifecycle-" + juce::Uuid().toString());
    expect(presetRoot.createDirectory().wasOk(), "lifecycle uses an isolated empty user-preset directory");

    auto processor = std::make_unique<SwaraXtAudioProcessor>();
    processor->setUserPresetDirectoryForTests(presetRoot);
    processor->prepareToPlay(48000.0, 256);
    processor->setExperimentalSvfEnabled(true);
    std::atomic<bool> stopAudio { false };
    std::atomic<int> rendered { 0 }, invalid { 0 };
    std::thread audio([&] {
        juce::AudioBuffer<float> buffer(2, 256);
        juce::MidiBuffer midi;
        midi.ensureSize(128);
        midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(110)), 0);
        for (int i = 0; i < 20000 && ! stopAudio.load(std::memory_order_acquire); ++i)
        {
            processor->processBlock(buffer, midi);
            midi.clear();
            if (! finite(buffer)) ++invalid;
            ++rendered;
        }
    });
    std::function<void(int)> pending;
    for (int cycle = 0; cycle < 12; ++cycle)
    {
        auto editor = std::make_unique<SwaraXtAudioProcessorEditor>(*processor);
        auto& main = editor->mainPanelForTests();
        click(main.dualSvfViewButtonForTests());
        click(main.dualSvfPanelForTests().routingForTests().buttonForTests(cycle % 3));
        expect(main.filterModelForTests().selectedIndex() == 1, "editor reopening reflects processor selection");
        pending = editor->contextMenuCallbackForTests();
        main.dualSvfPanelForTests().mode1ForTests().buttonForTests(0).triggerClick();
        if (cycle <= 4)
        {
            editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
            editor->setVisible(true);
            if (cycle == 4)
            {
                juce::Button* about = nullptr;
                for (int i = 0; i < editor->getNumChildComponents(); ++i)
                {
                    auto* surface = editor->getChildComponent(i);
                    for (int j = 0; j < surface->getNumChildComponents(); ++j)
                        if (auto* button = dynamic_cast<juce::Button*>(surface->getChildComponent(j));
                            button != nullptr && button->getTooltip() == "About Swara XT")
                            about = button;
                }
                expect(about != nullptr, "actual About button is found for teardown");
                if (about != nullptr)
                {
                    click(*about);
                    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
                    expect(image.isValid(), "About paints before its editor closes");
                }
            }
            else if (cycle != 1)
            {
                editor->showContextMenuForTests();
                if (cycle == 2)
                    juce::PopupMenu::dismissAllActiveMenus();
                if (cycle == 3)
                {
                    auto* modal = juce::Component::getCurrentlyModalComponent();
                    expect(modal != nullptr, "native popup exists before modal dismissal");
                    if (modal != nullptr)
                        modal->exitModalState(0);
                }
            }
            else
            {
                auto& preset = editor->presetSelectorForTests();
                expectPresetSelectorMatches(*processor, preset, "lifecycle-teardown");
                preset.showPopup();
                expect(preset.isPopupActive(), "preset popup is active when the editor closes");
            }
        }
        editor.reset();
        const auto before = processor->experimentalSvfSelection();
        const auto midiBefore = processor->getApvts().getRawParameterValue(swaraxt::IDs::midiChannel)->load();
        const auto qualityBefore = processor->filterQuality();
        pending(qualityBefore == swaraxt::FilterQuality::high ? 303 : 301);
        pending(midiBefore == 16.0f ? 400 : 416);
        pump(20);
        expect(equal(before, processor->experimentalSvfSelection()), "destroyed editor cancels pending child callbacks");
        expect(processor->getApvts().getRawParameterValue(swaraxt::IDs::midiChannel)->load() == midiBefore,
               "retired menu IDs leave the MIDI channel alone after teardown");
        expect(processor->filterQuality() == qualityBefore, "destroyed editor cancels pending quality selection");
    }
    stopAudio.store(true, std::memory_order_release);
    audio.join();
    expect(rendered.load() > 0 && invalid.load() == 0, "editor and popup destruction while actual audio processing continues");
    std::printf("Audio during editor lifecycle: blocks=%d, invalid=%d\n", rendered.load(), invalid.load());
    processor.reset();
    pending(416);
    pump(20);
    expect(presetRoot.deleteRecursively(), "lifecycle preset directory is removed");

    SwaraXtAudioProcessor displayProcessor;
    displayProcessor.setExperimentalSvfEnabled(true);
    displayProcessor.setExperimentalSvfRouting(ShruthiSvfDualRouting::parallel);
    displayProcessor.setExperimentalSvfMode2(ShruthiSvf2pMode::bandPass);
    SwaraXtAudioProcessorEditor editor(displayProcessor);
    auto& main = editor.mainPanelForTests();
    main.setDualSvfView(true);
    const auto screenshots = juce::File::getCurrentWorkingDirectory().getChildFile("screenshots");
    expect(screenshots.createDirectory().wasOk(), "screenshot evidence directory");
    int images = 0;
    for (auto skin : { swaraxt::ui::SkinId::pastel, swaraxt::ui::SkinId::midnightGold,
                      swaraxt::ui::SkinId::neonCobalt, swaraxt::ui::SkinId::jungle, swaraxt::ui::SkinId::rossocorsa })
        for (auto size : { swaraxt::ui::GuiSize::small, swaraxt::ui::GuiSize::medium, swaraxt::ui::GuiSize::large })
        {
            editor.setSkinForTests(skin);
            editor.setGuiSizeForTests(size);
            editor.resized();
            auto& panel = main.dualSvfPanelForTests();
            for (int i = 0; i < panel.getNumChildComponents(); ++i)
            {
                const auto* child = panel.getChildComponent(i);
                expect(panel.getLocalBounds().contains(child->getBounds()) && ! child->getBounds().isEmpty(),
                       "all detail controls have area inside panel");
            }
            expect(editor.getLocalBounds().contains(editor.getLocalArea(&panel, panel.getLocalBounds())),
                   "detail surface fits scaled editor");
            const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
            const auto file = screenshots.getChildFile("skin-" + juce::String(static_cast<int>(skin))
                + "-size-" + juce::String(static_cast<int>(size)) + ".png");
            if (auto output = file.createOutputStream())
                expect(juce::PNGImageFormat().writeImageToStream(image, *output), "real editor snapshot written");
            else expect(false, "open screenshot output");
            ++images;
            click(panel.closeForTests());
            expect(! panel.isVisible(), "close button hides detail surface");
            click(main.dualSvfViewButtonForTests());
            expect(panel.isVisible(), "detail surface reopens after scaling/skin change");
        }
    std::printf("Lifecycle: 12 editor cycles, pending menu/child callbacks; screenshots=%d\n", images);
    editor.setSkinForTests(swaraxt::ui::SkinId::pastel);
    editor.setGuiSizeForTests(swaraxt::ui::GuiSize::medium);
    const auto saveStateImage = [&](const char* name) {
        const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
        auto output = screenshots.getChildFile(name).createOutputStream();
        expect(output != nullptr && juce::PNGImageFormat().writeImageToStream(image, *output), "requested-state editor snapshot");
    };
    click(main.filterModelForTests().option(0));
    saveStateImage("classic-detail.png");
    main.setDualSvfView(false);
    saveStateImage("classic-main.png");
    click(main.filterModelForTests().option(1));
    main.setDualSvfView(true);
    click(main.dualSvfPanelForTests().routingForTests().buttonForTests(0));
    saveStateImage("section1-v03.png");
    click(main.dualSvfPanelForTests().routingForTests().buttonForTests(1));
    saveStateImage("serial-v03.png");
    expect(main.dualSvfPanelForTests().keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "Escape closes detail surface");
    expect(! main.dualSvfPanelForTests().isVisible(), "Escape leaves detail surface hidden");
}
}

#if JUCE_LINUX
#include <dlfcn.h>

// Default Xvfb resets when its last client disconnects, so ICCCM atoms do not
// survive a separate process. JUCE stores WM_PROTOCOLS with
// XInternAtom(..., only_if_exists) and then passes that atom to
// XChangeProperty. This console test is not a JUCEApplication, so JUCE does
// not install its X error handler and the default handler aborts on BadAtom.
// One connection is kept open so the server does not reset before JUCE opens
// its own display.
void keepResettingXvfbIcccmAtomsAlive()
{
    const char* displayName = std::getenv("DISPLAY");
    if (displayName == nullptr || displayName[0] == '\0')
        return;

    void* library = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL);
    if (library == nullptr)
        return;

    using OpenDisplay = void* (*)(const char*);
    using InternAtom = unsigned long (*)(void*, const char*, int);
    using FlushDisplay = int (*)(void*);
    auto openDisplay = reinterpret_cast<OpenDisplay>(dlsym(library, "XOpenDisplay"));
    auto internAtom = reinterpret_cast<InternAtom>(dlsym(library, "XInternAtom"));
    auto flushDisplay = reinterpret_cast<FlushDisplay>(dlsym(library, "XFlush"));
    if (openDisplay == nullptr || internAtom == nullptr || flushDisplay == nullptr)
        return;

    static void* heldDisplay = nullptr;
    heldDisplay = openDisplay(displayName);
    if (heldDisplay == nullptr)
        return;

    static const char* names[] = {
        "WM_PROTOCOLS",
        "WM_TAKE_FOCUS",
        "WM_DELETE_WINDOW",
        "_NET_WM_PING",
        "WM_CHANGE_STATE",
        "WM_STATE",
        "_NET_WM_WINDOW_TYPE",
        "_NET_WM_STATE",
        "_NET_WM_STATE_HIDDEN",
        "_NET_WM_STATE_MAXIMIZED_HORZ",
        "_NET_WM_STATE_MAXIMIZED_VERT",
    };
    for (const char* name : names)
        internAtom(heldDisplay, name, 0);
    flushDisplay(heldDisplay);
}
#endif

int main()
{
#if JUCE_LINUX
    keepResettingXvfbIcccmAtomsAlive();
#endif
    juce::ScopedJuceInitialiser_GUI juce;
    selectionMatrix();
    calibrationAndPersistence();
    aboutTypography();
    globalSelectors();
    qualitySelector();
    concurrentProcessing();
    coherentPublication();
    allocationAudit();
    presetSelectorPopulation();
    layoutAndLifetime();
    std::printf("Dual SVF GUI failures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
