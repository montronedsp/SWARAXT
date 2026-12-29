// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>
#include <iostream>
#include <memory>
#include <stdexcept>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

#include "Plugin/PluginEditor.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"
#include "Ui/SwaraXtBoardPanel.h"
#include "../Support/DispatchUntil.h"
#include "../Support/ParameterContractV2.h"

namespace {
using namespace swaraxt;
using Processor = SwaraXtAudioProcessor;

#if defined(_MSC_VER) && defined(_DEBUG)
thread_local bool processingAudio = false;
std::size_t heapOperations = 0;

int __cdecl countHeapOperations(int, void*, size_t, int, long, const unsigned char*, int)
{
    if (processingAudio)
        ++heapOperations;
    return 1;
}

struct HeapAudit {
    const _CRT_ALLOC_HOOK previous = _CrtSetAllocHook(countHeapOperations);
    ~HeapAudit() { _CrtSetAllocHook(previous); }
};
#endif

void renderBlock(Processor& processor, juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
#if defined(_MSC_VER) && defined(_DEBUG)
    const juce::ScopedValueSetter<bool> scope(processingAudio, true);
#endif
    processor.processBlock(audio, midi);
}

void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void set(Processor& processor, const char* id, float value)
{
    auto* p = processor.getApvts().getParameter(id);
    require(p != nullptr, "parameter exists");
    p->setValueNotifyingHost(p->convertTo0to1(value));
}

float get(Processor& processor, const char* id)
{
    return getParameterValue(processor.getApvts(), id);
}

juce::MemoryBlock state(Processor& processor)
{
    juce::MemoryBlock result;
    processor.getStateInformation(result);
    return result;
}

juce::MemoryBlock encode(const juce::ValueTree& tree)
{
    juce::MemoryBlock bytes;
    juce::AudioProcessor::copyXmlToBinary(*tree.createXml(), bytes);
    return bytes;
}

void restore(Processor& processor, const juce::MemoryBlock& bytes)
{
    processor.setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
}

void rendererState()
{
    std::unique_ptr<juce::AudioProcessor> instance(createPluginFilter());
    auto* p = dynamic_cast<Processor*>(instance.get());
    require(p != nullptr, "production plugin factory creates SWARA XT");
    test::checkParameterContract(*p, require);
    require(get(*p, IDs::dspFxProgram) == 0 && get(*p, IDs::fxRenderer) == 1, "fresh FX is Off with Fine selected");
    require(get(*p, IDs::synthesisHd) == 1, "oscillator default remains HD");
    set(*p, IDs::dspFxProgram, 7);
    require(get(*p, IDs::fxRenderer) == 1 && std::isinf(p->getTailLengthSeconds()),
            "first FX activation uses Fine");
    const auto fine = state(*p);
    set(*p, IDs::fxRenderer, 0);
    set(*p, IDs::dspFxProgram, 0);
    set(*p, IDs::dspFxProgram, 7);
    require(get(*p, IDs::fxRenderer) == 0, "Off preserves the explicit renderer selection");
    const auto legacy = state(*p);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(fine.getData(), static_cast<int>(fine.getSize()));
    require(xml != nullptr, "decode saved project");
    const auto project = juce::ValueTree::fromXml(*xml);
    auto historical = project.createCopy();
    historical.removeChild(historical.getChildWithProperty("id", IDs::fxRenderer), nullptr);
    const auto historicalBytes = encode(historical);
    auto fresh = std::make_unique<Processor>();
    restore(*fresh, historicalBytes);
    require(get(*fresh, IDs::dspFxProgram) == 7 && get(*fresh, IDs::fxRenderer) == 0,
            "historical project with active FX restores Legacy");
    restore(*fresh, fine);
    require(get(*fresh, IDs::fxRenderer) == 1, "explicit Fine project roundtrip");
    restore(*fresh, legacy);
    require(get(*fresh, IDs::fxRenderer) == 0, "explicit Legacy project roundtrip");

    auto badValue = project.createCopy();
    badValue.getChildWithProperty("id", IDs::fxRenderer).setProperty("value", "0.5", nullptr);
    auto duplicate = project.createCopy();
    duplicate.addChild(duplicate.getChildWithProperty("id", IDs::fxRenderer).createCopy(), -1, nullptr);
    const auto before = state(*fresh);
    for (const auto& invalid : { badValue, duplicate })
    {
        restore(*fresh, encode(invalid));
        require(state(*fresh) == before, "invalid renderer record rejects the whole project");
    }

    juce::TemporaryFile preset(".swaraxtpreset");
    require(preset.getFile().replaceWithData(historicalBytes.getData(), historicalBytes.getSize()),
            "write historical user preset");
    juce::String error;
    set(*fresh, IDs::fxRenderer, 1);
    require(fresh->loadPresetEntry({ "Historical FX", preset.getFile(), -1, false }, error)
            && get(*fresh, IDs::fxRenderer) == 0, "historical user preset restores Legacy");
    require(preset.getFile().replaceWithData(fine.getData(), fine.getSize()), "write explicit Fine user preset");
    require(fresh->loadPresetEntry({ "Fine FX", preset.getFile(), -1, false }, error)
            && get(*fresh, IDs::fxRenderer) == 1, "explicit Fine user preset roundtrip");

    struct FactoryRenderer {
        const char* name;
        int renderer;
    };
    constexpr FactoryRenderer sequencePresets[] {
        { "Drum and Buses Seq-160", 1 },
        { "Acidic Techno Seq-160", 0 },
        { "Territorial Pissings Seq-160", 0 },
        { "Natural Born Ravers Seq-160", 0 },
        { "Wobbler Seq-160", 1 }
    };
    for (int renderer : { 0, 1 })
    {
        for (int program = 0; program < p->getNumPrograms(); ++program)
        {
            const auto name = p->getProgramName(program);
            int expected = renderer;
            for (const auto& sequencePreset : sequencePresets)
                if (name == sequencePreset.name)
                    expected = sequencePreset.renderer;
            set(*p, IDs::fxRenderer, static_cast<float>(renderer));
            require(p->loadPresetEntry({ name, {}, program, true }, error), "factory program loads");
            require(get(*p, IDs::fxRenderer) == static_cast<float>(expected),
                    "factory selection retains the current or recalls the authored FX renderer");
        }
    }
}

void configure(Processor& p, double rate, int fx, float master, bool fine)
{
    set(p, IDs::osc1Shape, 1.0f);
    set(p, IDs::osc2Shape, 0.0f);
    set(p, IDs::mixBalance, 0.0f);
    set(p, IDs::mixNoise, 0.0f);
    set(p, IDs::mixSub, 0.0f);
    set(p, IDs::env2Attack, 0.0f);
    set(p, IDs::env2Sustain, 127.0f);
    set(p, IDs::dspFxProgram, static_cast<float>(fx));
    set(p, IDs::dspFxParam1, 87.0f);
    set(p, IDs::dspFxParam2, fx == 15 ? 0.0f : 57.0f);
    set(p, IDs::fxRenderer, fine ? 1.0f : 0.0f);
    set(p, IDs::master, master);
    p.prepareToPlay(rate, 128);
}

void compareMaster(double rate, int fx)
{
    auto a = std::make_unique<Processor>();
    auto b = std::make_unique<Processor>();
    configure(*a, rate, fx, 0.5f, true);
    configure(*b, rate, fx, 0.25f, fx != 0);
    float peak = 0.0f;
    float error = 0.0f;
    for (int repeat = 0; repeat < 3; ++repeat)
        for (const int n : { 1, 16, 32, 64, 128, 256, 512, 1024, 2048, 47, 319, 4097 })
        {
            juce::AudioBuffer<float> x(2, n), y(2, n), empty(2, 0);
            juce::MidiBuffer ma, mb, none;
            if (repeat == 0 && n == 1)
                ma.addEvent(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(99)), 0);
            mb = ma;
            renderBlock(*a, empty, none);
            renderBlock(*a, x, ma);
            renderBlock(*b, y, mb);
            for (int i = 0; i < n; ++i)
            {
                const float v = x.getSample(0, i), w = y.getSample(0, i);
                require(std::isfinite(v) && std::isfinite(w), "finite processed audio");
                require(v == x.getSample(1, i) && w == y.getSample(1, i), "Fine retains exact mono output");
                peak = std::max(peak, std::abs(v));
                error = std::max(error, std::abs(v - 2.0f * w));
            }
        }
    if (!(peak > 1.0e-6f && error < 1.0e-6f))
        std::cerr << "rate " << rate << ", FX " << fx << ", peak " << peak << ", gain error " << error << '\n';
    require(peak > 1.0e-6f && error < 1.0e-6f, "master is outside the FX feedback path");
    require(a->getLatencySamples() == b->getLatencySamples(), "unchanged reported latency");
}

void switchingAndPanic(bool hd, FilterQuality quality)
{
    auto p = std::make_unique<Processor>();
    set(*p, IDs::synthesisHd, hd ? 1.0f : 0.0f);
    p->setFilterQuality(quality);
    // Plain Delay has a finite Legacy tail, so publication distinguishes the two routes.
    configure(*p, 48000, 6, 0.5f, true);
    juce::AudioBuffer<float> audio(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    const auto render = [&](int blocks) {
        float peak = 0.0f;
        for (int block = 0; block < blocks; ++block)
        {
            renderBlock(*p, audio, midi);
            midi.clear();
            for (int i = 0; i < audio.getNumSamples(); ++i)
            {
                const auto x = audio.getSample(0, i);
                require(std::isfinite(x) && x == audio.getSample(1, i), "route transition remains finite and mono");
                peak = std::max(peak, std::abs(x));
            }
        }
        return peak;
    };
    for (int fine : { 1, 0, 1, 0, 1 })
    {
        set(*p, IDs::fxRenderer, static_cast<float>(fine));
        require(render(20) > 1.0e-6f, "held note survives FX renderer changes");
        require(std::isinf(p->engineForTests().boardTailSeconds()) == (fine == 1),
                "audio engine has adopted the renderer");
    }
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 123, 0), 0);
    require(render(48) > 1.0e-6f, "All Notes Off preserves the active Fine tail");
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
    render(8);
    require(render(96) == 0.0f, "panic clears Fine delay history");
    p->releaseResources();
    p->prepareToPlay(96000, 128);
    require(render(96) == 0.0f, "reprepare cannot resurrect delay history");
}

std::vector<float> renderPartition(double rate, const std::vector<int>& blockSizes)
{
    auto p = std::make_unique<Processor>();
    configure(*p, rate, 7, 0.5f, true);
    std::vector<float> output;
    constexpr int frames = 16384;
    for (int position = 0, index = 0; position < frames; ++index)
    {
        const auto count = std::min(frames - position, blockSizes[static_cast<size_t>(index) % blockSizes.size()]);
        juce::AudioBuffer<float> audio(2, count);
        juce::MidiBuffer midi;
        if (position == 0)
            midi.addEvent(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(110)), 0);
        constexpr int release = 4000;
        if (position <= release && release < position + count)
            midi.addEvent(juce::MidiMessage::noteOff(1, 48), release - position);
        renderBlock(*p, audio, midi);
        output.insert(output.end(), audio.getReadPointer(0), audio.getReadPointer(0) + count);
        position += count;
    }
    return output;
}

void blockPartition()
{
    for (const double rate : { 8000., 22050., 32000., 44100., 48000., 88200., 96000., 176400., 192000., 384000. })
        require(renderPartition(rate, {128}) == renderPartition(rate, {1, 47, 319, 4097, 16, 256}),
                "fixed and irregular block partitions produce identical Fine audio");
}

void editorAutomation()
{
    auto p = std::make_unique<Processor>();
    SwaraXtAudioProcessorEditor editor(*p);
    editor.setBoardEditorViewForTests(true);
    auto& boardPanel = editor.mainPanelForTests().boardPanelForTests();
    auto& renderer = boardPanel.rendererForTests();
    const auto output = juce::SystemStats::getEnvironmentVariable("SWARAXT_FINE_FX_GUI_OUTPUT", {});
    set(*p, IDs::dspFxProgram, 7);
    if (output.isNotEmpty())
        require(juce::File(output).createDirectory().wasOk(), "FX screenshot directory");
    for (const auto skin : { ui::SkinId::midnightGold, ui::SkinId::neonCobalt, ui::SkinId::pastel,
                             ui::SkinId::jungle, ui::SkinId::rossocorsa })
        for (const auto size : { ui::GuiSize::small, ui::GuiSize::medium, ui::GuiSize::large })
        {
            editor.setSkinForTests(skin);
            editor.setGuiSizeForTests(size);
            for (const int mode : { 0, 1 })
            {
                set(*p, IDs::fxRenderer, static_cast<float>(mode));
                auto& button = renderer.option(mode);
                require(renderer.selectedIndex() == mode && button.isVisible() && !button.getBounds().isEmpty(),
                        "external renderer automation selects visible FX control");
                require(button.getParentComponent()->getLocalBounds().contains(button.getBounds()),
                        "FX renderer control fits its row");
            }
            const auto bounds = boardPanel.getLocalArea(&renderer, renderer.getLocalBounds());
            require(boardPanel.getLocalBounds().contains(bounds), "FX renderer is inside its panel");
            if (output.isNotEmpty())
            {
                const auto name = "fine-fx-" + juce::String(static_cast<int>(skin)) + "-"
                                + juce::String(static_cast<int>(size)) + ".png";
                const auto snapshot = editor.createComponentSnapshot(editor.getLocalBounds(), true, 2.0f);
                const auto target = juce::File(output).getChildFile(name);
                auto stream = target.createOutputStream();
                require(stream != nullptr && stream->setPosition(0) && stream->truncate().wasOk()
                        && juce::PNGImageFormat().writeImageToStream(snapshot, *stream),
                        "write FX editor screenshot");
            }
        }
    require(get(*p, IDs::fxRenderer) == 1 && renderer.selectedIndex() == 1,
            "Fine is selected before clicking Legacy");
    renderer.option(0).triggerClick();
    require(test::dispatchUntil([&] { return get(*p, IDs::fxRenderer) == 0 && renderer.selectedIndex() == 0; }),
            "FX selector writes to the host parameter");
}
} // namespace

int main()
{
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
#if defined(_MSC_VER) && defined(_DEBUG)
        const HeapAudit heapAudit;
#endif
        rendererState();
        for (double rate : { 8000., 22050., 32000., 44100., 48000., 88200., 96000., 176400., 192000., 384000. })
            for (int fx = 0; fx <= 16; ++fx)
                compareMaster(rate, fx);
        for (const bool hd : { false, true })
            for (const auto quality : { FilterQuality::high, FilterQuality::normal, FilterQuality::eco })
                switchingAndPanic(hd, quality);
        blockPartition();
        editorAutomation();
#if defined(_MSC_VER) && defined(_DEBUG)
        std::cout << "Fine FX Debug CRT heap operations in processBlock: " << heapOperations << '\n';
        require(heapOperations == 0, "Fine FX callbacks allocate and free no CRT heap memory");
#endif
        std::cout << "Fine FX state, rates, host blocks, gain, switching, panic and GUI passed\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
