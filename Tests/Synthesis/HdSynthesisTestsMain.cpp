// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "avrlib_hd/research_renderer.h"
#include "Plugin/PluginProcessor.h"
#include "shruthi/resources.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace {

using Oscillator = avrlib_hd::ResearchOscillator;
using Renderer = avrlib_hd::SynthesisRenderer;
using Engine = swaraxt::SwaraXtEngine;
using Quality = swaraxt::FilterQuality;
namespace ids = swaraxt::IDs;
namespace fs = std::filesystem;
constexpr double pi = 3.14159265358979323846;
constexpr int rate = 48000;
constexpr int capacity = 192;
int failures = 0;

#if defined(_MSC_VER) && defined(_DEBUG)
thread_local bool inCallback = false;
std::size_t heapOperations = 0;
int __cdecl countHeapOperations(int, void*, size_t, int, long, const unsigned char*, int)
{
    if (inCallback)
        ++heapOperations;
    return 1;
}
#endif

void check(bool result, const char* message)
{
    if (!result)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

template <typename Range>
double rms(const Range& xs)
{
    return std::sqrt(std::inner_product(xs.begin(), xs.end(), xs.begin(), 0.0) / xs.size());
}

void testOscillator()
{
    constexpr int n = 4096;
    double worstSineResidual = 0.0;
    for (int bin : { 23, 115, 769 })
    {
        // This increment is exactly coherent over the analysis window.
        const auto increment = static_cast<uint32_t>(bin * ((1 << 24) / n));
        for (auto wave : { Oscillator::Wave::saw, Oscillator::Wave::triangle,
                           Oscillator::Wave::pulse, Oscillator::Wave::diagnosticSine })
        {
            Oscillator oscillator;
            std::array<float, n> result {};
            for (int i = 0; i < n; i += 40)
                oscillator.Render(wave, increment, 0, std::min(40, n - i), result.data() + i);

            std::array<double, n> expected {};
            for (int i = 0; i < n; ++i)
            {
                const auto angle = 2.0 * pi * double(bin * (i + 1)) / n;
                if (wave == Oscillator::Wave::diagnosticSine)
                    expected[i] = std::sin(angle);
                else
                {
                    for (int h = 1; h <= 64 && h * bin < n / 2; ++h)
                    {
                        const double fn = double(h * bin) / n;
                        const double gain = fn <= 0.45 ? 1.0
                            : std::pow(std::cos(10.0 * pi * (fn - 0.45)), 2);
                        if (wave == Oscillator::Wave::saw)
                            expected[i] -= gain * 2 * std::sin(h * angle) / (pi * h);
                        else if (h % 2 != 0 && wave == Oscillator::Wave::pulse)
                            expected[i] -= gain * 4 * std::sin(h * angle) / (pi * h);
                        else if (h % 2 != 0)
                            expected[i] -= gain * 8 * std::cos(h * angle) / (pi * pi * h * h);
                    }
                }
            }

            std::array<double, n> error {};
            std::transform(result.begin(), result.end(), expected.begin(), error.begin(),
                           [](float actual, double reference) { return actual - reference; });
            check(rms(error) < 6e-8, "band-limited waveform matches independent harmonic reference");
            if (wave == Oscillator::Wave::diagnosticSine)
                worstSineResidual = std::max(worstSineResidual, rms(error) / rms(expected));
        }
    }

    std::printf("Worst coherent diagnostic sine residual: %.2f dBc\n",
                20.0 * std::log10(worstSineResidual));
    Oscillator oscillator;
    std::array<float, 4096> pulse {}, silence {}, shape {};
    oscillator.Render(Oscillator::Wave::pulse, 115u * 4096u, 127,
                      static_cast<int>(pulse.size()), pulse.data());
    check(std::abs(std::accumulate(pulse.begin(), pulse.end(), 0.0)) < 1e-5,
          "narrow pulse has zero cycle mean");
    check(rms(pulse) > 0.005 && rms(pulse) < 0.085, "narrow pulse remains finite and audible");
    oscillator.Render(Oscillator::Wave::saw, 1u << 23, 127, 40, silence.data());
    check(rms(silence) == 0.0, "fundamental at Nyquist is muted");
    oscillator.Render(Oscillator::Wave::triangle, 115u * 4096u, 127,
                      static_cast<int>(shape.size()), shape.data());
    const double mean = std::accumulate(shape.begin(), shape.end(), 0.0) / shape.size();
    check(std::abs(mean - (127.0 / 256) * (127.0 / 256)) < 1e-7,
          "triangle parameter clips and retains the expected cycle mean");

    std::array<float, 80> first {}, split {};
    Oscillator a, b;
    a.Render(Oscillator::Wave::saw, 4'391'197, 0, 80, first.data());
    b.Render(Oscillator::Wave::saw, 4'391'197, 0, 40, split.data());
    b.Render(Oscillator::Wave::saw, 4'391'197, 0, 40, split.data() + 40);
    check(first == split, "phase is independent of render block partition");
}

void testWavetableOracle()
{
    std::array<uint8_t, 129> triangle {}, constant {};
    constant.fill(160);
    for (int i = 0; i <= 128; ++i)
        triangle[i] = static_cast<uint8_t>(64 + 2 * std::min(i, 128 - i));

    Oscillator oscillator;
    constexpr int n = 64;
    std::array<float, n> result {};
    // 1/8 cycle per sample leaves the fundamental and third harmonic
    // of this triangle. Its fourth harmonic is zero even without taper.
    oscillator.RenderWavetable(triangle.data(), constant.data(), 0.25f, 1u << 21,
                              n, result.data());
    for (int i = 0; i < n; ++i)
    {
        const double angle = (i + 1) * pi / 4;
        const double expected = 0.25 * 0.25 - 0.75 * 4 / (pi * pi)
            * (std::cos(angle) + std::cos(3 * angle) / 9);
        check(std::abs(result[i] - expected) < 3e-8,
              "band-limited wavetable agrees with an analytical piecewise-linear triangle");
    }
}

void testWavetableFrameChanges()
{
    constexpr auto stride = Oscillator::wavetableStride;
    std::array<uint8_t, 4 * stride> wave {};
    for (int frame = 0; frame < 4; ++frame)
        for (int i = 0; i < stride; ++i)
            wave[frame * stride + i] = static_cast<uint8_t>(80 + (i * (frame + 1)) % 83);
    const auto bank = Oscillator::AnalyzeWavetableBank<4>(wave.data());
    Oscillator changing, precomputed;
    std::array<float, 40> expected {}, actual {};
    for (int block = 0; block < 128; ++block)
    {
        const auto frame = (block * 7) % 4;
        const auto next = (frame + 1) % 4;
        const auto mix = (block % 17) / 17.0f;
        const auto step = 12000u + static_cast<uint32_t>(3013 * block);
        const auto* a = wave.data() + frame * stride;
        const auto* b = wave.data() + next * stride;
        changing.RenderWavetable(a, b, mix, step, 40, expected.data());
        precomputed.RenderWavetable(a, b, mix, step, 40, actual.data(), &bank[frame], &bank[next]);
        check(expected == actual, "precomputed frames preserve exact output through fast frame sweeps");
    }
    const auto* frame = wave.data();
    changing.RenderWavetable(frame, frame, 0, 100000u, 40, expected.data());
    wave.fill(192);
    changing.InvalidateWavetables();
    changing.RenderWavetable(frame, frame, 0, 100000u, 40, actual.data());
    check(std::all_of(actual.begin(), actual.end(), [](float x) { return x == 0.5f; }),
          "explicit cache invalidation observes replacement content at the same address");
}

void testComplexPhaseDelay()
{
    Oscillator sine, primary;
    avrlib_hd::ResearchAdvancedOscillator fm;
    constexpr int n = 160;
    const auto increment = 1u << 18;
    std::array<float, n> elementary {}, complex {};
    sine.Render(Oscillator::Wave::diagnosticSine, increment, 0, n, elementary.data());
    fm.Render(avrlib_hd::kRealFm, 0, 24, {}, increment, primary, n, complex.data());
    double error = 0.0, difference = 0.0;
    for (int i = 32; i < n; ++i)
    {
        error = std::max(error, std::abs(double(complex[i]) - elementary[i - 12]));
        difference = std::max(difference, std::abs(double(complex[i]) - elementary[i]));
    }
    std::printf("FM at zero index vs elementary sine: 12-native-sample aligned peak residual %.8g, unaligned %.8g\n",
                error, difference);
    check(error < 1e-4 && difference > 0.5 && sine.phase() == primary.phase(),
          "FM has 12 native samples of signal group delay with the same control phase");
}

void testFmAliasing()
{
    constexpr int n = 256;
    constexpr int fundamental = 47;
    constexpr int aliasBin = n - 4 * fundamental;
    constexpr uint32_t increment = fundamental * (1u << 24) / n;
    constexpr int parameter = 127;
    std::array<uint16_t, 25> ratios {};
    ratios.fill(768);  // Carrier and modulator at the documented 1:3 ratio.
    avrlib_hd::OscillatorTables tables {};
    tables.fm_frequency_ratios = ratios.data();
    avrlib_hd::ResearchAdvancedOscillator fm;
    Oscillator oscillator;
    std::array<float, n * 2> filtered {}, naive {};
    for (int i = 0; i < n * 2; i += 40)
        fm.Render(avrlib_hd::kRealFm, parameter, 24, tables, increment, oscillator,
                  std::min(40, n * 2 - i), filtered.data() + i);
    for (int i = 0; i < n * 2; ++i)
    {
        const double angle = 2 * pi * fundamental * (i + 1) / n;
        naive[i] = static_cast<float>(std::sin(angle + 2 * pi * parameter / 256
                  * (1 + std::sin(3 * angle))));
    }
    const auto amplitude = [](const auto& data, int bin) {
        double real = 0.0, imag = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double angle = 2 * pi * bin * i / n;
            real += data[n + i] * std::cos(angle);
            imag += data[n + i] * std::sin(angle);
        }
        return 2 * std::hypot(real, imag) / n;
    };
    const auto originalAlias = amplitude(naive, aliasBin);
    const auto hdAlias = amplitude(filtered, aliasBin);
    std::printf("FM 1:3 coherent first upper-sideband alias: native %.9g, HD %.9g\n",
                originalAlias, hdAlias);
    check(originalAlias > 0.1 && hdAlias < 0.001 && amplitude(filtered, fundamental) > 0.2,
          "local FM band-limiting rejects the aliased upper sideband and retains the carrier");
}

void testClosedVcaTransaction()
{
    std::array<uint16_t, 97> incrementTable {};
    incrementTable.fill(50'000);
    avrlib_hd::HdVoiceTables tables {};
    tables.oscillator_increments = incrementTable.data();

    avrlib_hd::Random random;
    random.Seed(0x5a31);
    avrlib_hd::HdVoice voice;
    voice.Init(&random);
    voice.set_tables(&tables);
    voice.set_envelope_tables({ shruthi::lut_res_env_portamento_increments,
                                shruthi::wav_res_env_expo });
    voice.set_synthesis_renderer(Renderer::hd);

    avrlib_hd::HdVoicePatch patch {};
    patch.osc[0].shape = avrlib_hd::kRealSaw;
    patch.osc[1].shape = avrlib_hd::kRealTriangle;
    patch.mix_balance = 45;
    const avrlib_hd::HdVoiceSystemSettings settings {};
    voice.ProcessBlock(patch, settings);
    const auto* output = voice.research_output();
    const auto* oscillator = voice.research_osc1();
    auto controlCode = [](float sample) {
        return static_cast<uint8_t>(std::lround(std::clamp(128.0f + sample * 128.0f, 0.0f, 255.0f)));
    };
    const auto previousMix = controlCode(output[0]);
    const auto previousOsc = oscillator[0];
    check(std::any_of(output, output + 40, [](float sample) { return sample != 0.0f; }),
          "open HD transaction publishes nonzero samples before closure");

    const auto mixerSeed = random.state();
    voice.set_volume(0);
    voice.ProcessBlock(patch, settings);
    const auto closedOsc = controlCode(oscillator[0]);
    check(voice.modulation_destination(avrlib_hd::kModDestVca) == 0,
          "test reaches the final closed VCA byte");
    check(voice.modulation_source(avrlib_hd::kModSourceAudio) == previousMix,
          "closing block consumes the preceding open mix as AUDIO");
    check(std::all_of(output, output + 40, [](float sample) { return sample == 0.0f; }),
          "first closed HD transaction replaces every previous output sample with float zero");
    check(previousOsc != oscillator[0] && previousMix != closedOsc,
          "closure fixture distinguishes fresh oscillator history from stale mix");
    check(random.state() == mixerSeed, "closed HD transaction leaves mixer RNG untouched");

    voice.set_volume(255);
    voice.ProcessBlock(patch, settings);
    check(voice.modulation_source(avrlib_hd::kModSourceAudio) == closedOsc,
          "reopening reads the preceding closed oscillator sample as AUDIO");
    check(random.state() != mixerSeed, "open HD transaction resumes mixer work");
    check(std::any_of(output, output + 40, [](float sample) { return sample != 0.0f; }),
          "reopening publishes newly rendered samples");
}

void testTransport()
{
    shruthi::HostAudioRing ring(Renderer::hd);
    std::array<float, 40> block {};
    for (int i = 0; i < 120; ++i)
    {
        for (int j = 0; j < 40; ++j)
            ring.OverwriteHd(static_cast<float>(j + i) / 16384);
        check(ring.readBlockRaw(block.data(), 40) == 40, "HD transport delivers full block");
        for (int j = 0; j < 40; ++j)
            check(block[j] == static_cast<float>(j + i) / 16384, "HD transport wraps exactly");
    }
    ring.OverwriteHd(0.000001f);
    check(!ring.setRendererWhenEmpty(Renderer::original), "cannot reinterpret unread HD samples");
    ring.Init();
    check(ring.readable() == 0 && ring.writable() == 511, "ring reset clears prior HD audio");
    check(ring.setRendererWhenEmpty(Renderer::original), "an empty ring can change storage domain");
    ring.Overwrite(129);
    check(ring.readBlockRaw(block.data(), 1) == 1 && block[0] == 1.0f / 128.0f,
          "the switched ring reads the byte domain");
}

void set(SwaraXtAudioProcessor& processor, const char* id, float value)
{
    auto* p = processor.getApvts().getParameter(id);
    check(p != nullptr, id);
    if (p != nullptr)
        p->setValueNotifyingHost(p->convertTo0to1(value));
}

void patch(SwaraXtAudioProcessor& p, int wave1, int wave2, int balance, int parameter,
           float cutoff, float resonance, int fx, int detune)
{
    for (int row = 1; row <= 12; ++row)
        set(p, ("mod.row" + std::to_string(row) + ".amount").c_str(), 0);
    set(p, ids::master, 0.6f);
    set(p, ids::osc1Shape, static_cast<float>(wave1));
    set(p, ids::osc1Param, static_cast<float>(parameter));
    set(p, ids::osc1Range, 0);
    set(p, ids::osc1Option, 0);
    set(p, ids::osc2Shape, static_cast<float>(wave2));
    set(p, ids::osc2Param, 0);
    set(p, ids::osc2Range, 0);
    set(p, ids::osc2Option, static_cast<float>(detune));
    set(p, ids::mixBalance, static_cast<float>(balance));
    set(p, ids::mixSub, 0);
    set(p, ids::mixNoise, 0);
    set(p, ids::postMixer, 0);
    set(p, ids::seqMode, 0);
    set(p, "mod.row9.source", shruthi::MOD_SRC_ENV_2);
    set(p, "mod.row9.destination", shruthi::MOD_DST_VCA);
    set(p, "mod.row9.amount", 63);
    set(p, ids::filterCutoff, cutoff);
    set(p, ids::filterResonance, resonance);
    set(p, ids::filterKeyTracking, 0);
    set(p, ids::filterEnvDepth, 0);
    set(p, ids::filterLfoDepth, 0);
    set(p, ids::env2Attack, 2);
    set(p, ids::env2Decay, 12);
    set(p, ids::env2Sustain, 127);
    set(p, ids::env2Release, 8);
    set(p, ids::dspFxProgram, static_cast<float>(fx));
}

struct Render {
    std::vector<float> audio, input;
    std::vector<double> callbackUs;
    int latency = 0;
    Engine::CpuProfile native {};
};

void capture(void* data, const Engine::DebugBlockCapture& b)
{
    auto& x = *static_cast<std::vector<float>*>(data);
    if (x.size() + static_cast<std::size_t>(b.samples) <= x.capacity())
        x.insert(x.end(), b.analogInput, b.analogInput + b.samples);
}

struct MixerProbe {
    int op = 0;
    int sub = 0;
    int shape = 0;
    int noise = -1;
    int factory = -1;
};

Render run(Renderer mode, int first, int second, int balance, int parameter,
           Quality quality, bool dual, int midi, float cutoff, float resonance,
           int fx = 0, int detune = 0, bool exerciseLifecycle = false, bool pitchMatrix = false,
           int length = rate * 2, MixerProbe mixer = {})
{
    auto processor = std::make_unique<SwaraXtAudioProcessor>(mode);
    if (mixer.factory < 0)
    {
        patch(*processor, first, second, balance, parameter, cutoff, resonance, fx, detune);
        set(*processor, ids::osc1Option, static_cast<float>(mixer.op));
        set(*processor, ids::mixSub, static_cast<float>(mixer.sub));
        set(*processor, ids::mixSubShape, static_cast<float>(mixer.shape));
    }
    else
    {
        processor->setCurrentProgram(mixer.factory);
        check(processor->getCurrentProgram() == mixer.factory, "factory program selected");
    }
    if (mixer.noise >= 0)
        set(*processor, ids::mixNoise, static_cast<float>(mixer.noise));
    if (pitchMatrix)
    {
        set(*processor, "mod.row1.source", shruthi::MOD_SRC_PITCH_BEND);
        set(*processor, "mod.row1.destination", shruthi::MOD_DST_VCO_1);
        set(*processor, "mod.row1.amount", 32);
    }
    processor->setFilterQuality(quality);
    processor->setExperimentalSvfEnabled(dual);
    processor->prepareToPlay(rate, capacity);

    Render result;
    result.audio.reserve(rate * 2);
    result.input.reserve(rate * 2);
    result.callbackUs.reserve(rate * 2 / 32);
    result.latency = processor->getLatencySamples();
    auto& engine = processor->engineForTests();
    engine.setDebugTapSink(&result.input, capture);
    juce::AudioBuffer<float> audio(2, capacity);
    juce::MidiBuffer messages;
    messages.ensureSize(4096);
    int position = 0;
    int block = 0;
    auto schedule = [&](int time, const juce::MidiMessage& msg) {
        if (time >= position && time < position + audio.getNumSamples())
            messages.addEvent(msg, time - position);
    };
    constexpr std::array<int, 4> sizes { 127, 32, 192, 65 };
    while (position < length)
    {
        const int n = std::min(length - position, sizes[block++ % sizes.size()]);
        audio.setSize(2, n, false, false, true);
        messages.clear();
        schedule(0, juce::MidiMessage::noteOn(1, midi, static_cast<juce::uint8>(100)));
        if (pitchMatrix)
            schedule(rate / 2, juce::MidiMessage::pitchWheel(1, 16383));
        if (exerciseLifecycle)
        {
            schedule(12000, juce::MidiMessage::controllerEvent(1, 120, 0));
            schedule(36000, juce::MidiMessage::noteOn(1, midi + 1, static_cast<juce::uint8>(100)));
            schedule(58000, juce::MidiMessage::noteOff(1, midi + 1));
            if (position < 50000 && position + n >= 50000)
            {
                set(*processor, ids::osc1Param, 100);
                processor->setExperimentalSvfEnabled(!dual);
            }
        }
        else
            schedule(3 * rate / 2, juce::MidiMessage::noteOff(1, midi));

        const auto start = std::chrono::steady_clock::now();
#if defined(_MSC_VER) && defined(_DEBUG)
        inCallback = true;
#endif
        processor->processBlock(audio, messages);
#if defined(_MSC_VER) && defined(_DEBUG)
        inCallback = false;
#endif
        result.callbackUs.push_back(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count());
        result.audio.insert(result.audio.end(), audio.getReadPointer(0),
                            audio.getReadPointer(0) + n);
        position += n;
    }
    engine.setDebugTapSink(nullptr, nullptr);
    result.native = engine.cpuProfileForTests();
    return result;
}

void emit(const fs::path& directory, const std::string& name, const Render& r)
{
    auto dump = [&](const char* label, const auto& v) {
        std::ofstream out(directory / (name + label), std::ios::binary);
        out.write(reinterpret_cast<const char*>(v.data()),
                  static_cast<std::streamsize>(v.size() * sizeof(v[0])));
        check(bool(out), "capture output written");
    };
    dump("-host.f32", r.audio);
    dump("-native.f32", r.input);
    dump("-callback.f64", r.callbackUs);
    std::ofstream profile(directory / (name + "-native-profile.txt"));
    profile << r.native.nativeBlocksRendered << ' ' << r.native.nativeVoiceNanoseconds << '\n';
    check(bool(profile), "native voice profile written");
}

void testStartupAudio()
{
    auto original = std::make_unique<SwaraXtAudioProcessor>();
    check(original->getCurrentProgram() == 0, "Original still starts on Saw Bass");

    const std::unique_ptr<juce::AudioProcessor> instance(createPluginFilter());
    auto* hd = static_cast<SwaraXtAudioProcessor*>(instance.get());
    check(swaraxt::getParameterValue(hd->getApvts(), ids::synthesisHd) == 1.0f,
          "new plugin instances select HD");
    hd->prepareToPlay(rate, capacity);
    juce::AudioBuffer<float> audio(2, capacity);
    juce::MidiBuffer midi;
    midi.ensureSize(4096);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    float peak = 0.0f;
    for (int i = 0; i < 80; ++i)
    {
        hd->processBlock(audio, midi);
        peak = std::max(peak, audio.getMagnitude(0, capacity));
        midi.clear();
    }
    std::printf("Fresh HD instance: factory program %d, MIDI 60 peak %.9f\n",
                hd->getCurrentProgram(), static_cast<double>(peak));
    check(hd->getCurrentProgram() == 0, "HD starts on Saw Bass with its sub oscillator");
    check(peak > 0.005f, "a fresh HD instance renders audible audio without editing its patch");
}

void testRendererState()
{
    auto hd = std::make_unique<SwaraXtAudioProcessor>(Renderer::hd);
    auto original = std::make_unique<SwaraXtAudioProcessor>(Renderer::original);
    const auto selected = [](const SwaraXtAudioProcessor& p) {
        return swaraxt::getParameterValue(p.getApvts(), ids::synthesisHd);
    };
    const auto noise = [](const SwaraXtAudioProcessor& p) {
        return swaraxt::getParameterValue(p.getApvts(), ids::mixNoise);
    };
    const auto* rendererParam = hd->getApvts().getParameter(ids::synthesisHd);
    check(rendererParam->getParameterIndex() == hd->getParameters().size() - 1
              && !rendererParam->isAutomatable(), "renderer choice is appended and non-automatable");
    const auto loadFactory = [](SwaraXtAudioProcessor& p, int index) {
        juce::String error;
        return p.loadPresetEntry({ {}, {}, index, true }, error);
    };
    for (int i = 0; i < hd->getNumPrograms(); ++i)
    {
        check(loadFactory(*hd, i) && loadFactory(*original, i),
              "factory presets load in both renderers");
        check(selected(*hd) == 1.0f && selected(*original) == 0.0f,
              "factory browsing retains the renderer per instance");
        if (i == 10)
            check(noise(*hd) == 2.0f && noise(*original) == 0.0f,
                  "explicit Self-Osc Filter load sets the visible Noise value");
        else
            check(noise(*hd) == noise(*original), "other factory presets share Noise values");
    }

    check(loadFactory(*hd, 10), "explicitly reload Self-Osc Filter in HD");
    set(*hd, ids::synthesisHd, 0);
    check(noise(*hd) == 2.0f, "switching to Original does not change Noise");
    check(loadFactory(*original, 10), "explicitly reload Self-Osc Filter in Original");
    set(*original, ids::synthesisHd, 1);
    check(noise(*original) == 0.0f, "switching to HD does not inject Noise");

    juce::MemoryBlock state;
    original->getStateInformation(state);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    check(xml != nullptr, "host state can be decoded");
    if (xml == nullptr) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    const auto renderer = tree.getChildWithProperty("id", ids::synthesisHd);
    check(renderer.isValid(), "saved state includes the renderer");
    const auto applyHost = [&](const juce::ValueTree& value) {
        juce::MemoryBlock bytes;
        juce::AudioProcessor::copyXmlToBinary(*value.createXml(), bytes);
        hd->setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
    };
    applyHost(tree);
    check(selected(*hd) == 1.0f && noise(*hd) == 0.0f, "new project restores HD and exact Noise");
    auto legacy = tree.createCopy();
    legacy.removeChild(legacy.getChildWithProperty("id", ids::synthesisHd), nullptr);
    applyHost(legacy);
    check(selected(*hd) == 0.0f && noise(*hd) == 0.0f, "legacy project restores as Original");
    auto explicitOriginal = tree.createCopy();
    explicitOriginal.getChildWithProperty("id", ids::synthesisHd).setProperty("value", 0.0, nullptr);
    set(*hd, ids::synthesisHd, 1);
    applyHost(explicitOriginal);
    check(selected(*hd) == 0.0f, "new project restores explicit Original independently of current state");

    auto bad = tree.createCopy();
    bad.getChildWithProperty("id", ids::synthesisHd).setProperty("value", "0.5", nullptr);
    bad.getChildWithProperty("id", ids::mixNoise).setProperty("value", 10, nullptr);
    applyHost(bad);
    check(selected(*hd) == 0.0f && noise(*hd) == 0.0f, "malformed renderer is rejected before mutation");
    auto duplicate = tree.createCopy();
    duplicate.addChild(renderer.createCopy(), -1, nullptr);
    applyHost(duplicate);
    check(selected(*hd) == 0.0f, "duplicate renderer record is rejected");

    const juce::TemporaryFile preset(".swaraxtpreset");
    const auto applyPreset = [&](const juce::ValueTree& value) {
        juce::MemoryBlock bytes;
        juce::AudioProcessor::copyXmlToBinary(*value.createXml(), bytes);
        juce::String error;
        return preset.getFile().replaceWithData(bytes.getData(), bytes.getSize())
            && hd->loadPresetEntry({ "Renderer test", preset.getFile(), -1, false }, error);
    };
    check(applyPreset(tree) && selected(*hd) == 1.0f, "new user preset applies saved HD");
    check(applyPreset(legacy) && selected(*hd) == 1.0f, "legacy user preset preserves HD");
    check(applyPreset(explicitOriginal) && selected(*hd) == 0.0f, "new user preset applies saved Original");
    check(applyPreset(legacy) && selected(*hd) == 0.0f, "legacy user preset preserves Original");
}

struct SwitchTrace
{
    bool seen = false;
    bool hd = false;
    float previousLastInput = 0.0f;
    float previousVca = 0.0f;
    int changes = 0;
    bool bounded = true;
};

void captureSwitch(void* context, const Engine::DebugBlockCapture& b)
{
    auto& trace = *static_cast<SwitchTrace*>(context);
    if (b.samples <= 0) return;
    if (trace.seen && trace.hd != b.hdRenderer)
    {
        ++trace.changes;
        trace.bounded = trace.bounded && trace.previousLastInput == 0.0f && trace.previousVca > 0.0f
            && b.vca > 0 && std::abs(b.analogInput[0]) <= 0.125f;
    }
    trace.seen = true;
    trace.hd = b.hdRenderer;
    trace.previousLastInput = b.analogInput[b.samples - 1];
    trace.previousVca = static_cast<float>(b.vca);
}

void testRendererHandoff()
{
    struct Scene { int wave1, wave2, op, sub, fx; };
    for (const auto& scene : { Scene{1, 2, 0, 0, 0}, Scene{1, 8, 1, 0, 0},
                               Scene{10, 4, 2, 0, 0}, Scene{4, 10, 9, 0, 0},
                               Scene{1, 2, 0, 8, 0}, Scene{1, 2, 0, 0, 7} })
    {
        auto p = std::make_unique<SwaraXtAudioProcessor>(Renderer::original);
        patch(*p, scene.wave1, scene.wave2, 48, 80, 4500, 0.2f, scene.fx, 8);
        set(*p, ids::osc1Option, static_cast<float>(scene.op));
        set(*p, ids::mixSub, scene.sub == 0 ? 0.0f : 100.0f);
        set(*p, ids::mixSubShape, static_cast<float>(scene.sub));
        set(*p, ids::env2Release, 76);
        p->prepareToPlay(rate, capacity);
        auto& engine = p->engineForTests();
        SwitchTrace trace;
        engine.setDebugTapSink(&trace, captureSwitch);
        juce::AudioBuffer<float> audio(2, capacity);
        juce::MidiBuffer midi;
        midi.ensureSize(4096);
        float peak = 0.0f;
        const auto process = [&](int n) {
            audio.setSize(2, n, false, false, true);
#if defined(_MSC_VER) && defined(_DEBUG)
            inCallback = true;
#endif
            p->processBlock(audio, midi);
#if defined(_MSC_VER) && defined(_DEBUG)
            inCallback = false;
#endif
            midi.clear();
            peak = std::max(peak, audio.getMagnitude(0, n));
            check(std::all_of(audio.getReadPointer(0), audio.getReadPointer(0) + n,
                              [](float x) { return std::isfinite(x); }), "switch output remains finite");
        };

        // Let the existing FX lifecycle settle independently of renderer edits.
        process(capacity);
        for (int i = 0; i < 250 && !engine.dormantForTests(); ++i) process(capacity);
        const bool initiallyDormant = engine.dormantForTests();
        check(initiallyDormant || scene.fx != 0, "FX-off setup reaches dormancy");
        peak = 0.0f;
        set(*p, ids::synthesisHd, 1);
        for (int i = 0; i < 4; ++i) process(capacity);
        check(!initiallyDormant || (engine.dormantForTests() && peak == 0.0f),
              "renderer toggle does not wake an idle instrument");
        trace = {};
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(110)), 7);
        if (scene.op == 9)
            midi.addEvent(juce::MidiMessage::noteOn(1, 55, static_cast<juce::uint8>(110)), 9);
        for (int i = 0; i < 10; ++i) process(capacity);
        check(trace.seen && trace.hd && peak > 0.001f, "dormant renderer choice applies to an audible wake");

        if (scene.sub != 0)
        {
            midi.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
            midi.addEvent(juce::MidiMessage::noteOn(1, 50, static_cast<juce::uint8>(115)), 5);
        }
        set(*p, ids::synthesisHd, 0);
        for (int i = 0; i < 6; ++i) process(i % 2 == 0 ? 65 : capacity);
        check(!trace.hd && trace.changes == 1, "a sustained note hands off to Original once");
        midi.addEvent(juce::MidiMessage::noteOff(1, scene.sub == 0 ? 48 : 50), 0);
        if (scene.op == 9) midi.addEvent(juce::MidiMessage::noteOff(1, 55), 1);
        process(17);
        set(*p, ids::synthesisHd, 1);
        for (int i = 0; i < 6; ++i) process(i % 2 == 0 ? 32 : capacity);
        check(trace.hd && trace.changes == 2 && trace.bounded,
              "the handoff fades before changing domain and preserves the release envelope");

        for (int i = 0; i < 64; ++i)
        {
            set(*p, ids::synthesisHd, static_cast<float>(i & 1));
            if (i % 8 == 0)
            {
                midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 1);
            }
            process(16);
        }
        for (int i = 0; i < 6; ++i) process(capacity);
        check(trace.hd && trace.bounded, "rapid toggles converge to the last admitted renderer");
        check(p->getLatencySamples() == static_cast<int>(std::ceil(Engine::outputLatencyNativeSamples(rate)
            * rate / Engine::kInternalSampleRate)), "renderer switching does not add host latency");
    }
}

void testShapeMatrix()
{
    for (int shape = 0; shape <= 34; ++shape)
        for (int note : { 36, 69, 105, 127 })
            for (int parameter : { 0, 127 })
            {
                const auto rendered = run(Renderer::hd, shape, 0, 0, parameter, Quality::eco, false,
                                          note, 15000, 0, 0, 0, false, false, rate / 6);
                const auto& input = rendered.input;
                const auto valid = !input.empty() && std::all_of(input.begin(), input.end(),
                    [](float value) { return std::isfinite(value) && std::abs(value) < 4.0f; });
                const auto level = input.empty() ? 0.0 : rms(input);
                const bool expectedLevel = shape == 0 ? level == 0.0 : level > 1e-5;
                if (!valid || !expectedLevel)
                    std::fprintf(stderr, "Shape %d MIDI %d parameter %d native RMS %.9f\n",
                                 shape, note, parameter, level);
                check(valid && expectedLevel, "admitted primary shape reaches the analog input");
            }
}

void testMixerMatrix()
{
    using Advanced = avrlib_hd::ResearchAdvancedOscillator;
    constexpr uint32_t cycle = 1u << 24;
    std::array<uint8_t, 4> resets {};
    Advanced::MasterWraps(cycle * 7 / 8, cycle / 4, 4, resets.data());
    check(resets == std::array<uint8_t, 4> {16, 0, 0, 0},
          "hard sync reconstructs the master's fractional wrap");
    Oscillator slave;
    Advanced advanced;
    float sample = 0;
    advanced.Render(avrlib_hd::kRealSaw, 0, 24, {}, cycle / 8, slave, 1,
                    &sample, resets.data());
    check(slave.phase() == cycle / 16, "hard sync resets the slave at the master's wrap");

    for (int op = 0; op < 14; ++op)
    {
        const auto audio = run(Renderer::hd, 1, 2, 55, 32, Quality::eco, false, 60,
                               5500, 0, 0, 68, false, false, rate / 4, {op});
        const bool valid = !audio.input.empty() && std::all_of(audio.input.begin(), audio.input.end(),
            [](float x) { return std::isfinite(x) && std::abs(x) < 4.0f; });
        check(valid, "mixer operator remains finite");
        if (op != avrlib_hd::kMixOpPingPongSeq)
            check(valid && rms(audio.input) > 0.005, "mixer operator renders active sources");
    }

    std::array<uint16_t, 97> incrementTable {};
    incrementTable.fill(50'000);
    avrlib_hd::HdVoiceTables tables {};
    tables.oscillator_increments = incrementTable.data();
    avrlib_hd::Random random;
    avrlib_hd::HdVoice voice;
    voice.Init(&random);
    voice.set_tables(&tables);
    voice.set_envelope_tables({ shruthi::lut_res_env_portamento_increments, shruthi::wav_res_env_expo });
    voice.set_synthesis_renderer(Renderer::hd);
    avrlib_hd::HdVoicePatch patch {};
    patch.osc[0].shape = avrlib_hd::kRealSaw;
    patch.osc[0].option = avrlib_hd::kMixOpPingPongSeq;
    voice.set_modulation_source(avrlib_hd::kModSourceSeq, 0);
    voice.ProcessBlock(patch, {});
    const auto* out = voice.research_output();
    check(std::all_of(out, out + 40, [](float x) { return x == 0.0f; }), "sequence mask can silence every source");
    voice.set_modulation_source(avrlib_hd::kModSourceSeq, 32);
    voice.ProcessBlock(patch, {});
    check(std::any_of(out, out + 40, [](float x) { return x != 0.0f; }), "sequence mask can open oscillator 1");

    patch.osc[0].option = avrlib_hd::kMixOpRingMod;
    patch.osc[1].shape = avrlib_hd::kRealTriangle;
    patch.mix_balance = 45;
    voice.ProcessBlock(patch, {});
    for (int i = 0; i < 40; ++i)
    {
        const double x = voice.research_osc1()[i], y = voice.research_osc2()[i];
        const double expected = (75.0 / 255.0) * x + (180.0 / 255.0) * x * y / 2;
        check(std::abs(out[i] - expected) < 1e-7,
              "RING MOD blends oscillator 1 with the firmware-scaled product");
    }

    for (int shape = 0; shape <= 10; ++shape)
    {
        const auto audio = run(Renderer::hd, 0, 0, 0, 0, Quality::eco, false, 52,
                               6000, 0, 0, 0, false, false, rate / 4, {0, 100, shape});
        check(!audio.input.empty() && rms(audio.input) > 0.005,
              "pitched sub or transient operates without either primary oscillator");
    }

    const auto noise = run(Renderer::hd, 0, 0, 0, 0, Quality::eco, false, 60,
                           5500, 0, 0, 0, false, false, rate / 4, {0, 0, 0, 12});
    check(!noise.input.empty() && rms(noise.input) > 0.005, "mixer noise renders without a primary oscillator");
    check(std::any_of(noise.input.begin(), noise.input.end(), [](float x) {
        return x != 0.0f && std::abs(x) < 1.0f / 128 && std::abs(x * 128 - std::round(x * 128)) > 1e-4f;
    }), "mixer noise contributes below the native byte step");
}

float peakOf(const std::vector<float>& audio)
{
    float peak = 0.0f;
    for (float sample : audio)
    {
        if (!std::isfinite(sample))
            return std::numeric_limits<float>::infinity();
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

int captureFactory(const fs::path& directory)
{
    fs::create_directories(directory);
    std::ofstream summary(directory / "factory.csv");
    summary << "name,program,osc_note,renderer,host_peak,board_input_rms\n";
    for (const int note : { 36, 60 })
    {
        for (int program = 0; program < 57; ++program)
        {
            for (const auto renderer : { Renderer::original, Renderer::hd })
            {
                const auto take = run(renderer, 0, 0, 0, 0, Quality::high, false, note,
                                      0, 0, 0, 0, false, false, rate * 2, {0, 0, 0, -1, program});
                const auto name = "preset-" + std::to_string(program) + "-midi" + std::to_string(note);
                const std::string mode = renderer == Renderer::original ? "original" : "hd";
                emit(directory, name + "-" + mode, take);
                summary << name << ',' << program << ',' << note << ',' << mode << ','
                        << peakOf(take.audio) << ',' << (take.input.empty() ? 0.0 : rms(take.input)) << '\n';
            }
        }
        const auto seed = run(Renderer::hd, 0, 0, 0, 0, Quality::high, false, note,
                              0, 0, 0, 0, false, false, rate * 2, {0, 0, 0, 2, 10});
        const auto name = "self-osc-noise-control-2-midi" + std::to_string(note);
        emit(directory, name, seed);
        summary << name << ",10," << note << ",hd-with-noise,"
                << peakOf(seed.audio) << ',' << (seed.input.empty() ? 0.0 : rms(seed.input)) << '\n';
    }
    return bool(summary) && failures == 0 ? 0 : 1;
}

int captureSelfOscillator(const fs::path& directory)
{
    fs::create_directories(directory);
    std::ofstream manifest(directory / "takes.csv");
    manifest << "file,renderer,quality,midi,sample_rate,noise\n";
    for (const int hostRate : {8000, 44100, 48000, 96000, 192000, 384000})
    for (const int note : {36, 48, 60, 72, 84, 96})
    for (const auto quality : {Quality::eco, Quality::normal, Quality::high})
    for (const auto renderer : {Renderer::original, Renderer::hd})
    {
        auto p = std::make_unique<SwaraXtAudioProcessor>(renderer);
        juce::String error;
        if (!p->loadPresetEntry({ {}, {}, 10, true }, error)) return 1;
        p->setFilterQuality(quality);
        p->prepareToPlay(hostRate, capacity);
        std::vector<float> output;
        const int length = 4 * hostRate;
        output.reserve(static_cast<std::size_t>(length));
        juce::AudioBuffer<float> audio(2, capacity);
        juce::MidiBuffer midi;
        midi.ensureSize(4096);
        for (int offset = 0, block = 0; offset < length; ++block)
        {
            constexpr int sizes[] { 192, 65, 127, 32 };
            const int count = std::min(length - offset, sizes[block % 4]);
            audio.setSize(2, count, false, false, true);
            midi.clear();
            for (int second = 0; second < 4; ++second)
            {
                const int position = second * hostRate - offset;
                if (position >= 0 && position < count)
                    midi.addEvent(second % 2 == 0 ? juce::MidiMessage::noteOn(1, note, juce::uint8(100))
                                                  : juce::MidiMessage::noteOff(1, note), position);
            }
            p->processBlock(audio, midi);
            output.insert(output.end(), audio.getReadPointer(0), audio.getReadPointer(0) + count);
            offset += count;
        }
        const auto mode = renderer == Renderer::hd ? "hd" : "original";
        const auto file = std::string(mode) + "-" + std::to_string(int(quality))
            + "-" + std::to_string(note) + "-" + std::to_string(hostRate) + ".f32";
        std::ofstream raw(directory / file, std::ios::binary);
        raw.write(reinterpret_cast<const char*>(output.data()),
                  static_cast<std::streamsize>(output.size() * sizeof(float)));
        if (!raw || !std::isfinite(peakOf(output))) return 1;
        manifest << file << ',' << mode << ',' << int(quality) << ',' << note << ',' << hostRate << ','
                 << swaraxt::getParameterValue(p->getApvts(), ids::mixNoise) << '\n';
    }
    return manifest ? 0 : 1;
}

int benchmarkCallbackCost()
{
    struct Scene { const char* name; int wave1, wave2; };
    const Scene scenes[] { {"double-fm", 10, 10}, {"cz-vowel", avrlib_hd::kRealCzReso, avrlib_hd::kRealVowel},
                           {"wavetable-sweep", 11, 33}, {"elementary", 1, 2} };
    std::puts("scene,rate,block,trial,renderer,native_us,median_us,p95_us,p99_us,max_us,deadline_misses,n");
    for (const auto& scene : scenes)
    for (const int hostRate : {48000, 96000, 192000, 384000})
    for (const int count : {16, 64, 192})
    for (int trial = 0; trial < 3; ++trial)
    for (int order = 0; order < 2; ++order)
    {
        const auto mode = (order + trial) % 2 == 0 ? Renderer::original : Renderer::hd;
        auto p = std::make_unique<SwaraXtAudioProcessor>(mode);
        patch(*p, scene.wave1, scene.wave2, 63, 117, 9000, 0.72f, 7, 0);
        set(*p, ids::osc2Param, 107);
        set(*p, ids::dspFxParam1, 110);
        set(*p, ids::dspFxParam2, 54);
        if (scene.wave1 == 11)
        {
            set(*p, ids::lfo1Rate, 127);
            set(*p, "mod.row1.source", shruthi::MOD_SRC_LFO_1);
            set(*p, "mod.row1.destination", shruthi::MOD_DST_PWM_1);
            set(*p, "mod.row1.amount", 63);
            set(*p, "mod.row2.source", shruthi::MOD_SRC_LFO_1);
            set(*p, "mod.row2.destination", shruthi::MOD_DST_PWM_2);
            set(*p, "mod.row2.amount", -63);
        }
        p->setFilterQuality(Quality::high);
        p->prepareToPlay(hostRate, count);
        juce::AudioBuffer<float> audio(2, count);
        juce::MidiBuffer midi;
        midi.ensureSize(4096);
        midi.addEvent(juce::MidiMessage::noteOn(1, 36, juce::uint8(105)), 0);
        for (int i = 0; i < 20; ++i)
        {
            p->processBlock(audio, midi);
            midi.clear();
        }
        auto& engine = p->engineForTests();
        engine.resetCpuProfileForTests();
        std::array<double, 1500> duration {};
        for (auto& sample : duration)
        {
            const auto start = std::chrono::steady_clock::now();
            p->processBlock(audio, midi);
            sample = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        }
        const auto& profile = engine.cpuProfileForTests();
        if (profile.nativeBlocksRendered == 0) return 1;
        const double deadline = 1000000.0 * count / hostRate;
        const auto misses = std::count_if(duration.begin(), duration.end(), [deadline](double t) {
            return t > deadline;
        });
        std::sort(duration.begin(), duration.end());
        const auto percentile = [&](double q) {
            return duration[static_cast<std::size_t>(q * (duration.size() - 1))];
        };
        std::printf("%s,%d,%d,%d,%s,%.5f,%.5f,%.5f,%.5f,%.5f,%lld,%zu\n",
                    scene.name, hostRate, count, trial, mode == Renderer::hd ? "hd" : "original",
                    double(profile.nativeVoiceNanoseconds) / (1000.0 * profile.nativeBlocksRendered),
                    percentile(0.5), percentile(0.95), percentile(0.99), duration.back(),
                    static_cast<long long>(misses), duration.size());
    }
    return 0;
}

void testProcessor(const fs::path& directory)
{
    const auto original = run(Renderer::original, 0, 1, 2, 0, Quality::high, false, 69, 15000, 0);
    const auto hd = run(Renderer::hd, 0, 1, 2, 0, Quality::high, false, 69, 15000, 0);
    const auto belowByte = [](float sample) {
        return sample != 0 && std::abs(sample) < 1.0f / 128.0f
            && std::abs(sample * 128.0f - std::round(sample * 128.0f)) > 1e-4f;
    };
    check(std::none_of(original.input.begin(), original.input.end(), belowByte),
          "Original analog input remains on the byte grid at unity post-mixer gain");
    check(std::count_if(hd.input.begin(), hd.input.end(), belowByte) > 1000,
          "HD delivers sub-byte signal information at the analog input");
    check(hd.latency > 0 && original.latency == hd.latency, "renderer preserves reported latency");
    const auto quiet = run(Renderer::hd, 0, 0, 0, 0, Quality::high, false, 60, 3000, 0);
    const auto bits = run(Renderer::hd, 1, 1, 0, 0, Quality::high, false, 60, 3000, 0,
                          0, 0, false, false, rate / 4, {avrlib_hd::kMixOpBits});
    check(!quiet.input.empty() && rms(quiet.input) == 0.0 && rms(quiet.audio) == 0.0,
          "HD silence stays exact at the circuit and host output");
    check(!bits.input.empty() && rms(bits.input) > 0.005,
          "BITS renders its deliberate integer-domain operator");
    check(std::all_of(bits.input.begin(), bits.input.end(), [](float x) {
        return x * 128.0f == std::round(x * 128.0f);
    }), "BITS retains its deliberately quantized output");

    for (const auto quality : { Quality::eco, Quality::normal, Quality::high })
        for (const bool dual : { false, true })
        {
            auto sample = run(Renderer::hd, 2, 3, 42, 0, quality, dual, 45, 6000, 20, 0, 0, true);
            check(sample.latency == hd.latency, "latency remains fixed across filter banks and qualities");
            check(std::all_of(sample.audio.begin(), sample.audio.end(), [](float x) { return std::isfinite(x); }),
                  "HD panic, wake, automation and bank switch remain finite");
            auto segmentPeak = [&](int lo, int hi) {
                return std::any_of(sample.audio.begin() + lo, sample.audio.begin() + hi,
                                   [](float x) { return std::abs(x) > 0.005f; });
            };
            check(segmentPeak(1000, 11000) && segmentPeak(38000, 46000), "HD notes render before and after panic");
            check(!segmentPeak(20000, 33000), "panic drains without stale HD sound");
        }

    const auto modulated = run(Renderer::hd, 1, 0, 0, 0, Quality::normal, false,
                               69, 15000, 0, 0, 0, false, true);
    auto cycles = [&](std::size_t start, std::size_t count) {
        int result = 0;
        for (auto i = start + 1; i < start + count; ++i)
            if (modulated.input[i - 1] <= 0.0f && modulated.input[i] > 0.0f)
                ++result;
        return result;
    };
    if (modulated.input.size() >= 47000)
    {
        const double before = cycles(8000, 12000);
        const double after = cycles(35000, 12000);
        // Full bend is 127 in the signed source domain. A depth of 32 adds
        // 4064 to the 14-bit destination, giving 1016 pitch units (128/semitone).
        const double expectedRatio = std::exp2(1016.0 / (128.0 * 12.0));
        check(before > 0.0 && std::abs(after / before - expectedRatio) < 0.035,
              "firmware VCO modulation matrix controls the HD phase increment");
    }
    else
        check(false, "VCO modulation capture covers both settled pitch windows");

    if (directory.empty())
        return;

    fs::create_directories(directory);
    emit(directory, "low-level-original", original);
    emit(directory, "low-level-hd", hd);
    for (const auto mode : { Renderer::original, Renderer::hd })
    {
        const std::string suffix = mode == Renderer::original ? "-original" : "-hd";
        for (const auto note : { 36, 69, 108 })
            for (const auto wave : { 1, 2, 3 })
                emit(directory, "osc" + std::to_string(wave) + "-midi" + std::to_string(note) + suffix,
                     run(mode, wave, 0, 0, 0, Quality::high, false, note, 15000, 0));
        emit(directory, "resonant-bass" + suffix,
             run(mode, 1, 2, 42, 20, Quality::high, false, 36, 1900, 44, 0, 8));
        emit(directory, "subtractive" + suffix,
             run(mode, 3, 1, 48, 37, Quality::high, false, 60, 4800, 30, 0, 13));
        emit(directory, "fx-on" + suffix,
             run(mode, 1, 2, 42, 20, Quality::high, false, 36, 1900, 44, 5, 8));
    }
}

}  // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc == 3 && std::string(argv[1]) == "--factory")
        return captureFactory(fs::path(argv[2]));
    if (argc == 3 && std::string(argv[1]) == "--self-oscillator")
        return captureSelfOscillator(fs::path(argv[2]));
    if (argc == 2 && std::string(argv[1]) == "--callback-benchmark")
        return benchmarkCallbackCost();
    testOscillator();
    testWavetableOracle();
    testWavetableFrameChanges();
    testComplexPhaseDelay();
    testFmAliasing();
    testTransport();
    testClosedVcaTransaction();
    testStartupAudio();
#if defined(_MSC_VER) && defined(_DEBUG)
    const auto previous = _CrtSetAllocHook(countHeapOperations);
#endif
    testRendererState();
    testRendererHandoff();
    testProcessor(argc == 2 ? fs::path(argv[1]) : fs::path());
    testShapeMatrix();
    testMixerMatrix();
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetAllocHook(previous);
    std::printf("Callback heap operations: %zu\n", heapOperations);
    check(heapOperations == 0, "no Debug CRT heap changes in processBlock");
#endif
    std::printf("HD synthesis regressions: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
