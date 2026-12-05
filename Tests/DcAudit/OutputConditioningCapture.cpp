// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace swaraxt;
namespace fs = std::filesystem;
constexpr int blockSize = 256;

struct Transport final : juce::AudioPlayHead {
    double rate = 48000.0;
    int64_t sample = 0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p;
        p.setIsPlaying(true);
        p.setBpm(120.0);
        p.setTimeInSamples(sample);
        p.setTimeInSeconds(static_cast<double>(sample) / rate);
        p.setPpqPosition(2.0 * static_cast<double>(sample) / rate);
        return p;
    }
};

struct HostCapture {
    std::array<std::array<float, 4>, blockSize> rows{};
    size_t count = 0;
    uint64_t next = 0;
    bool chronological = true;

    static void observe(void* context, const SwaraXtEngine::HostDcAuditSample& s) {
        auto& c = *static_cast<HostCapture*>(context);
        c.chronological &= s.hostIndex == c.next++;
        if (c.count == c.rows.size()) {
            c.chronological = false;
            return;
        }
        const int flags = (s.dormant ? 1 : 0) | (s.srcSample ? 2 : 0)
            | (s.dcDrain ? 4 : 0) | (s.blockerApplied ? 8 : 0) | (s.panicDeclick ? 32 : 0);
        c.rows[c.count++] = {s.preBlocker, s.postBlocker, static_cast<float>(flags),
                            static_cast<float>(s.effect)};
    }
};

struct NativeCapture {
    struct Row {
        uint64_t hostIndex;
        std::array<float, 8> stages;
    };
    static_assert(sizeof(Row) == 40);
    const HostCapture& host;
    std::array<Row, 2048> rows{};
    size_t count = 0;
    bool complete = true;

    static void observe(void* context, const SwaraXtEngine::DebugBlockCapture& block) {
        auto& capture = *static_cast<NativeCapture*>(context);
        for (int i = 0; i < block.samples; ++i) {
            if (capture.count == capture.rows.size()) {
                capture.complete = false;
                return;
            }
            capture.rows[capture.count++] = {capture.host.next,
                {block.postShruthiMixer[i], block.vcaGain[i], block.preFx[i], block.rawFx[i],
                 block.filterOutput[i], block.postVca[i], block.dualUndelayed[i],
                 block.activeFx ? 1.0f : 0.0f}};
        }
    }
};

struct Scenario {
    std::string name;
    int preset = 0;
    int effect = -1;
    int cv1 = 128;
    int cv2 = 128;
    int route = -1;
    int mode1 = 0;
    int mode2 = 0;
    int note = 48;
    int velocity = 100;
    double rate = 48000.0;
    bool panic = false;
    bool nativeCapture = false;
    int synthesis = -1;
    int quality = -1;
    int control2 = -1;
    float mixerOut = 1.0f; // positive means retain the factory setting
};

void setParam(SwaraXtAudioProcessor& processor, const char* id, float value) {
    auto* parameter = processor.getApvts().getParameter(id);
    if (!parameter) throw std::runtime_error(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void writeBytes(std::ofstream& file, const void* data, size_t bytes) {
    file.write(static_cast<const char*>(data), static_cast<std::streamsize>(bytes));
    if (!file) throw std::runtime_error("cannot write capture");
}

void render(const Scenario& s, int sustain, int release, const fs::path& out,
            std::ofstream& manifest) {
    auto processor = std::make_unique<SwaraXtAudioProcessor>();
    processor->setCurrentProgram(s.preset);
    if (processor->getCurrentProgram() != s.preset) throw std::runtime_error("factory load failed");
    juce::MemoryBlock factoryState;
    processor->getStateInformation(factoryState);
    {
        std::ofstream state(out / (s.name + ".state"), std::ios::binary);
        writeBytes(state, factoryState.getData(), factoryState.getSize());
    }
    if (s.effect >= 0) {
        setParam(*processor, IDs::dspFxProgram, static_cast<float>(s.effect));
        setParam(*processor, IDs::dspFxParam1, static_cast<float>(s.cv1));
        setParam(*processor, IDs::dspFxParam2, static_cast<float>(s.cv2));
    }
    if (s.route >= 0) {
        constexpr ShruthiSvfDualRouting routes[] { ShruthiSvfDualRouting::section1,
            ShruthiSvfDualRouting::serial, ShruthiSvfDualRouting::parallel };
        constexpr ShruthiSvf2pMode modes[] { ShruthiSvf2pMode::lowPass,
            ShruthiSvf2pMode::bandPass, ShruthiSvf2pMode::highPass };
        processor->setExperimentalSvfRouting(routes[s.route]);
        processor->setExperimentalSvfMode1(modes[s.mode1]);
        processor->setExperimentalSvfMode2(modes[s.mode2]);
        processor->setExperimentalSvfEnabled(true);
    }
    if (s.synthesis >= 0)
        setParam(*processor, IDs::synthesisHd, static_cast<float>(s.synthesis));
    if (s.quality >= 0)
        processor->setFilterQuality(static_cast<swaraxt::FilterQuality>(s.quality));
    if (s.control2 >= 0) {
        processor->setExperimentalSvfControl2(static_cast<swaraxt::ShruthiSvfSection2Control>(s.control2));
        processor->setExperimentalSvfCutoff2(73);
        processor->setExperimentalSvfResonance2(38);
    }
    if (s.mixerOut <= 0.0f) setParam(*processor, IDs::postMixer, s.mixerOut);
    const auto actual = [&](const char* id) { return processor->getApvts().getRawParameterValue(id)->load(); };
    Transport transport;
    transport.rate = s.rate;
    processor->setPlayHead(&transport);
    processor->prepareToPlay(s.rate, blockSize);
    HostCapture capture;
    NativeCapture native{capture};
    auto& engine = processor->engineForTests();
    engine.setHostDcAuditSink(&capture, HostCapture::observe);
    std::ofstream nativeSignal;
    if (s.nativeCapture) {
        nativeSignal.open(out / (s.name + ".native"), std::ios::binary);
        if (!nativeSignal) throw std::runtime_error("cannot open native capture");
        engine.setDebugTapSink(&native, NativeCapture::observe);
    }
    juce::AudioBuffer<float> audio(2, blockSize);
    juce::MidiBuffer midi;
    midi.ensureSize(4096);
    std::ofstream signal(out / (s.name + ".f32"), std::ios::binary);

    const auto blockAt = [&](double seconds) { return static_cast<int>(std::ceil(seconds * s.rate / blockSize)); };
    const int on = blockAt(1.0);
    const int off = on + blockAt(sustain);
    const int retrigger = off + blockAt(release);
    const int secondOff = retrigger + blockAt(0.5);
    const int end = secondOff + blockAt(5.0);
    for (int b = 0; b < end; ++b) {
        midi.clear();
        if (b == on || b == retrigger)
            midi.addEvent(juce::MidiMessage::noteOn(1, s.note, static_cast<juce::uint8>(s.velocity)), 0);
        if (b == off || b == secondOff)
            midi.addEvent(s.panic && b == off ? juce::MidiMessage::allSoundOff(1)
                                               : juce::MidiMessage::noteOff(1, s.note), 0);
        capture.count = 0;
        native.count = 0;
        processor->processBlock(audio, midi);
        if (!capture.chronological || capture.count != blockSize)
            throw std::runtime_error("host tap does not cover every output sample");
        for (int i = 0; i < blockSize; ++i) {
            const auto index = static_cast<size_t>(i);
            const float left = audio.getSample(0, i);
            if (!std::isfinite(left) || left != capture.rows[index][1]
                || left != audio.getSample(1, i))
                throw std::runtime_error("host output differs from the audit tap");
        }
        writeBytes(signal, capture.rows.data(), sizeof(capture.rows));
        if (s.nativeCapture) {
            if (!native.complete) throw std::runtime_error("native capture overflow");
            writeBytes(nativeSignal, native.rows.data(), native.count * sizeof(NativeCapture::Row));
        }
        transport.sample += blockSize;
    }
    engine.setHostDcAuditSink(nullptr, nullptr);
    if (s.nativeCapture) engine.setDebugTapSink(nullptr, nullptr);
    processor->setPlayHead(nullptr);
    processor->releaseResources();
    manifest << s.name << ',' << s.preset << ',' << std::quoted(processor->getProgramName(s.preset).toStdString())
             << ',' << actual(IDs::dspFxProgram) << ',' << actual(IDs::dspFxParam1) << ',' << actual(IDs::dspFxParam2)
             << ',' << s.route << ',' << s.mode1 << ',' << s.mode2 << ',' << s.note << ',' << s.velocity
             << ',' << s.rate << ',' << on * blockSize << ',' << off * blockSize << ',' << retrigger * blockSize
             << ',' << secondOff * blockSize << ',' << end * blockSize << ',' << s.panic << '\n';
    manifest.flush();
    if (!manifest) throw std::runtime_error("cannot write capture inventory");
    std::printf("Captured %s (%d host samples)\n", s.name.c_str(), end * blockSize);
    std::fflush(stdout);
}
}

#include "../RateConversion/InstrumentRateStudy.h"

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI juce;
    try {
        if (argc != 5) throw std::runtime_error("usage: Capture <new directory> <factory|variants|effects|routes|panic|panic-stages|worst|integration-factory|integration-controls|rate-transients|rate-cpu> <sustain seconds> <release seconds>");
        const fs::path out = argv[1];
        const std::string mode = argv[2];
        const int sustain = std::stoi(argv[3]);
        const int release = std::stoi(argv[4]);
        if (sustain < 1 || sustain > 120 || release < 1 || release > 120)
            throw std::runtime_error("invalid duration");
        if (!fs::create_directory(out)) throw std::runtime_error("output directory already exists");
        if (mode == "rate-transients") { captureRateTransients(out); return 0; }
        if (mode == "rate-cpu") { benchmarkRateConversion(out); return 0; }
        std::ofstream manifest(out / "cases.csv");
        manifest << "case,preset,name,effect,cv1,cv2,route,mode1,mode2,note,velocity,rate,on,off,retrigger,second_off,samples,panic\n";
        auto catalog = std::make_unique<SwaraXtAudioProcessor>();
        const int programs = catalog->getNumPrograms();
        catalog.reset();
        if (mode == "factory" || mode == "variants") {
            constexpr int notes[] {12, 24, 36, 48, 60, 72, 84, 96};
            constexpr int velocities[] {100, 64, 127, 40, 110, 1, 90, 127};
            for (int index = 0; index < programs; ++index) {
                Scenario s;
                s.name = "preset-" + std::to_string(index);
                s.preset = index;
                s.note = notes[index % 8];
                s.velocity = velocities[index % 8];
                if (mode == "factory") render(s, sustain, release, out, manifest);
                else {
                    const auto prefix = s.name;
                    for (int route : {-1, 0}) for (int effect : {0, 1}) {
                        s.name = prefix + (route < 0 ? "-classic" : "-dual") + (effect ? "-on" : "-off");
                        s.route = route;
                        s.effect = effect;
                        render(s, sustain, release, out, manifest);
                    }
                }
            }
        } else if (mode == "integration-factory") {
            for (int synthesis : {0, 1})
                for (int index = 0; index < programs; ++index) {
                    Scenario s;
                    s.synthesis = synthesis;
                    s.quality = static_cast<int>(swaraxt::FilterQuality::normal);
                    s.preset = index;
                    s.name = "renderer-" + std::to_string(synthesis) + "-preset-" + std::to_string(index);
                    s.note = 36 + (index % 5) * 7;
                    render(s, sustain, release, out, manifest);
                }
        } else if (mode == "integration-controls") {
            for (int synthesis : {0, 1})
                for (int quality : {0, 1, 2})
                    for (int control : {-1, 0, 1, 2})
                        for (int effect : {0, 3}) {
                            Scenario s;
                            s.synthesis = synthesis;
                            s.quality = quality;
                            s.control2 = control;
                            s.route = control < 0 ? -1 : (control % 2 == 0 ? 1 : 2);
                            s.mode1 = 0;
                            s.mode2 = (control + 2) % 3;
                            s.mixerOut = static_cast<float>(-9 * ((quality + control + 1) % 3));
                            s.effect = effect;
                            s.name = "renderer-" + std::to_string(synthesis) + "-quality-" + std::to_string(quality)
                                + "-control-" + std::to_string(control) + "-effect-" + std::to_string(effect);
                            render(s, sustain, release, out, manifest);
                        }
        } else if (mode == "effects" || mode == "panic" || mode == "panic-stages") {
            const bool panic = mode != "effects";
            for (int route : {-1, 0}) for (int effect = 0; effect <= 16; ++effect) {
                if (mode == "panic-stages" && effect != 1 && effect != 3 && effect != 16) continue;
                for (int value : {0, 127}) {
                    if (panic && value == 0) continue;
                    Scenario s;
                    s.name = (route < 0 ? "classic-" : "dual-") + std::to_string(effect) + "-" + std::to_string(value);
                    s.route = route;
                    s.panic = panic;
                    s.nativeCapture = mode == "panic-stages";
                    s.effect = effect;
                    s.cv1 = value;
                    s.cv2 = value;
                    render(s, sustain, release, out, manifest);
                }
            }
        } else if (mode == "routes") {
            for (int route = 0; route < 3; ++route) for (int mode1 = 0; mode1 < 3; ++mode1)
                for (int mode2 = 0; mode2 < (route == 0 ? 1 : 3); ++mode2) for (int effect : {0, 1}) {
                    Scenario s;
                    s.name = "dual-" + std::to_string(route) + "-" + std::to_string(mode1)
                        + "-" + std::to_string(mode2) + "-" + std::to_string(effect);
                    s.route = route;
                    s.mode1 = mode1;
                    s.mode2 = mode2;
                    s.effect = effect;
                    render(s, sustain, release, out, manifest);
                }
        } else if (mode == "worst") {
            for (int effect : {1, 2, 3, 8, 10}) {
                for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
                    Scenario s;
                    s.name = "dual-" + std::to_string(effect) + "-" + std::to_string(static_cast<int>(rate));
                    s.effect = effect;
                    s.cv1 = s.cv2 = 127;
                    s.route = 0;
                    s.rate = rate;
                    s.nativeCapture = rate == 48000.0;
                    render(s, sustain, release, out, manifest);
                }
            }
        } else throw std::runtime_error("unknown suite");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
