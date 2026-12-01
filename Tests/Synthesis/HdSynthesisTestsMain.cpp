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
    ring.Init();
    check(ring.readable() == 0 && ring.writable() == 511, "ring reset clears prior HD audio");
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

    auto hd = std::make_unique<SwaraXtAudioProcessor>(Renderer::hd);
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
    check(hd->getCurrentProgram() == 1, "HD starts on the compatible Pulse Lead factory patch");
    check(peak > 0.005f, "a fresh HD instance renders audible audio without editing its patch");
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
    testOscillator();
    testWavetableOracle();
    testFmAliasing();
    testTransport();
    testClosedVcaTransaction();
    testStartupAudio();
#if defined(_MSC_VER) && defined(_DEBUG)
    const auto previous = _CrtSetAllocHook(countHeapOperations);
#endif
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
