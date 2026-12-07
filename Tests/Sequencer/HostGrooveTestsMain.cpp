// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
// Independent Shruthi groove oracle and HOST alignment regression.
// Expected PPQ values replay Part's per-clock swing update and scale each
// nominal cycle independently of the production prefix table.

#include <JuceHeader.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <vector>

#include "Engine/SequenceState.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"
#include "shruthi/part.h"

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

constexpr int kGrooveLut[6][16] = {
    { 127, 127, -127, -127, 127, 127, -127, -127, 127, 127, -127, -127, 127, 127, -127, -127 },
    { 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127 },
    { -63, -63, 127, 0, -127, 0, 0, 88, 0, 0, 88, -50, -88, 0, 88, 0 },
    { 19, 44, 93, -4, 32, -53, -90, -127, 117, 32, -102, -53, 105, -53, 93, -53 },
    { 88, -101, 107, -95, 88, -88, 50, -38, 65, -88, 101, -95, 101, -127, 63, -31 },
    { 70, -84, 84, -112, 84, -98, 112, -98, 54, -70, 127, -84, 127, -112, 84, -84 }
};

int scaleAt(int groove, int index, int amount)
{
    const int product = kGrooveLut[groove][index] * amount;
    const int swung = product >= 0 ? product / 512 : -((-product + 511) / 512);
    return 128 + swung;
}

// Independent of GrooveClock.h. Replays the production Part clock: step starts
// at 0xff, the LUT index is masked with 0x0f, and swing is resampled on every
// clock before the step advances. The sum is the gaps before `tick`.
int64_t firmwareUnits(uint64_t tick, uint64_t stepTicks, int length, int groove, int amount)
{
    int step = 0xff;
    int prescaler = 0;
    int64_t units = 0;
    const int clocksPerStep = static_cast<int>(stepTicks < 1 ? 1 : stepTicks);
    for (uint64_t clock = 0; clock < tick; ++clock)
    {
        units += scaleAt(groove, step & 0x0f, amount);
        if (prescaler == 0)
        {
            step = (step + 1) & 0xff;
            if (step >= length)
                step = 0;
        }
        ++prescaler;
        if (prescaler >= clocksPerStep)
            prescaler = 0;
    }
    return units;
}

double oraclePpq(uint64_t tick, uint64_t stepTicks, int length, int groove, int amount)
{
    return static_cast<double>(firmwareUnits(tick, stepTicks, length, groove, amount)) / 3072.0;
}

double tempoPreservingPpq(uint64_t tick, uint64_t stepTicks, int length, int groove, int amount)
{
    const auto period = stepTicks * static_cast<uint64_t>(length);
    const auto cycle = tick / period;
    const auto referenceStart = cycle == 0 ? uint64_t{0} : period;
    const auto start = firmwareUnits(referenceStart, stepTicks, length, groove, amount);
    const auto end = firmwareUnits(referenceStart + period, stepTicks, length, groove, amount);
    const auto at = firmwareUnits(referenceStart + tick % period, stepTicks, length, groove, amount);
    return static_cast<double>(cycle * period) / 24.0
        + static_cast<double>(period) / 24.0 * static_cast<double>(at - start) / static_cast<double>(end - start);
}

// The pre-correction HOST scheduler. It ignores the groove template.
double legacyHostPpq(uint64_t tick, uint64_t stepTicks, int amount)
{
    const uint64_t pairTicks = stepTicks * 2;
    const uint64_t pair = tick / pairTicks;
    const uint64_t position = tick % pairTicks;
    const double stepBeats = static_cast<double>(stepTicks) / 24.0;
    const double swing = static_cast<double>(amount) / 127.0 * 0.45;
    const double pairStart = static_cast<double>(pair) * stepBeats * 2.0;
    if (position < stepTicks)
        return pairStart + static_cast<double>(position) / 24.0 * (1.0 + swing);
    return pairStart + stepBeats * (1.0 + swing)
        + static_cast<double>(position - stepTicks) / 24.0 * (1.0 - swing);
}

uint8_t legacyAlignStep(uint64_t ticks, uint8_t duration)
{
    if (ticks == 0)
        return 0xff;
    return static_cast<uint8_t>(((ticks - 1) / duration) & 0x0f);
}

void setInt(SwaraXtAudioProcessor& processor, const char* id, int value)
{
    auto* parameter = processor.getApvts().getParameter(id);
    expect(parameter != nullptr, id);
    if (parameter != nullptr)
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(value)));
}

class TestPlayHead : public juce::AudioPlayHead {
 public:
    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override
    {
        juce::AudioPlayHead::PositionInfo position;
        position.setBpm(bpm);
        if (providePpq)
            position.setPpqPosition(ppq);
        position.setIsPlaying(playing);
        return position;
    }

    double bpm = 120.0;
    double ppq = 0.0;
    bool playing = true;
    bool providePpq = true;
};

void processBlock(SwaraXtAudioProcessor& processor, int samples, juce::MidiBuffer* midi = nullptr)
{
    juce::AudioBuffer<float> buffer(2, samples);
    buffer.clear();
    juce::MidiBuffer local;
    processor.processBlock(buffer, midi != nullptr ? *midi : local);
}

void testLegacyTemplateCollision()
{
    constexpr uint64_t kStepTicks = 6;
    const double swing = legacyHostPpq(kStepTicks * 2 + 3, kStepTicks, 127);
    const double shuffle = legacyHostPpq(kStepTicks * 2 + 3, kStepTicks, 127);
    expect(swing == shuffle, "legacy HOST swing ignores the groove template");
    const double oracleSwing = oraclePpq(kStepTicks * 2 + 3, kStepTicks, 16, 0, 127);
    const double oracleShuffle = oraclePpq(kStepTicks * 2 + 3, kStepTicks, 16, 1, 127);
    expect(std::abs(oracleSwing - oracleShuffle) > 0.01,
           "firmware swing and shuffle differ where their LUT rows differ");
    expect(std::abs(swing - oracleShuffle) > 0.01,
           "legacy HOST timing is not the shuffle profile");

    // groove 0, amount 127, length 16, 6 clocks/step.
    // scale(15) + 5 * scale(0) = 96 + 5 * 159 = 891.
    // The retired per-step model used 6 * scale(15) = 576.
    const int64_t units = firmwareUnits(6, 6, 16, 0, 127);
    expect(units == 891, "swing tick 6 follows the per-clock firmware sum");
    expect(units != 576, "the per-step model is not the firmware sum");
}

void testHostMatchesOracle(SwaraXtAudioProcessor& processor)
{
    setInt(processor, swaraxt::IDs::seqClockMode, 1);
    setInt(processor, swaraxt::IDs::seqMode, shruthi::SEQUENCER_MODE_SEQ);
    processBlock(processor, 64);

    auto& part = processor.engineForTests().shruthiPart();
    auto* settings = part.mutable_sequencer_settings();
    settings->arp_clock_division = 7;
    const uint64_t stepTicks = part.clock_ticks_per_step();
    expect(stepTicks == 6, "division 7 is six MIDI clocks per step");

    const int amounts[] = { 0, 1, 16, 32, 63, 64, 96, 126, 127 };
    setInt(processor, swaraxt::IDs::arpGate, 7);
    for (int groove = 0; groove < 6; ++groove)
    {
        for (int length = 1; length <= 16; ++length)
        {
            auto snapshot = processor.sequenceState().snapshot();
            snapshot.grooveTemplate = static_cast<uint8_t>(groove);
            snapshot.length = static_cast<uint8_t>(length);
            processor.sequenceState().store(snapshot);
            for (int amount : amounts)
            {
                setInt(processor, swaraxt::IDs::seqSwing, amount);
                processBlock(processor, 32);
                double previous = -1.0;
                for (uint64_t tick = 0; tick < 48; ++tick)
                {
                    const double expected = tempoPreservingPpq(tick, stepTicks, length, groove, amount);
                    const double actual = processor.engineForTests().hostTickPpqForTests(tick);
                    if (std::abs(actual - expected) > 1.0e-9)
                    {
                        std::printf("FAIL: groove %d amount %d length %d tick %llu expected %.8f actual %.8f\n",
                                    groove, amount, length,
                                    static_cast<unsigned long long>(tick), expected, actual);
                        ++failures;
                        return;
                    }
                    if (tick > 0 && !(actual > previous))
                    {
                        std::printf("FAIL: groove timing went backwards at tick %llu\n",
                                    static_cast<unsigned long long>(tick));
                        ++failures;
                        return;
                    }
                    previous = actual;
                    if (amount == 0 && std::abs(actual - static_cast<double>(tick) / 24.0) > 1.0e-12)
                    {
                        std::printf("FAIL: amount 0 is not straight time at tick %llu\n",
                                    static_cast<unsigned long long>(tick));
                        ++failures;
                        return;
                    }
                }
            }
        }
    }

    const uint64_t lateTick = 1000003;
    const double lateExpected = tempoPreservingPpq(lateTick, stepTicks, 16, 5, 127);
    const double lateActual = processor.engineForTests().hostTickPpqForTests(lateTick);
    expect(std::abs(lateActual - lateExpected) < 1.0e-6, "long monkey timeline matches the oracle");
    const double legacy = legacyHostPpq(3, stepTicks, 127);
    expect(std::abs(processor.engineForTests().hostTickPpqForTests(3) - legacy) > 0.001,
           "monkey no longer follows the generic swing curve");
}

void testAlignment(SwaraXtAudioProcessor& processor)
{
    auto& part = processor.engineForTests().shruthiPart();
    auto* settings = part.mutable_sequencer_settings();
    settings->arp_clock_division = 7;
    const uint8_t duration = part.clock_ticks_per_step();
    const uint8_t modes[] = { shruthi::SEQUENCER_MODE_SEQ, shruthi::SEQUENCER_MODE_ARP };
    for (uint8_t mode : modes)
    {
        settings->seq_mode = mode;
        settings->arp_pattern = 0;
        for (int length = 1; length <= 16; ++length)
        {
            settings->pattern_size = static_cast<uint8_t>(length);
            settings->pattern_rotation = 3;
            const uint64_t probes[] = {
                0, 1, duration, static_cast<uint64_t>(duration) * static_cast<uint64_t>(length),
                static_cast<uint64_t>(duration) * static_cast<uint64_t>(length) + 1,
                static_cast<uint64_t>(duration) * (static_cast<uint64_t>(length) * 20 + 4) + 3
            };
            for (uint64_t count : probes)
            {
                part.Start(false);
                for (uint64_t tick = 0; tick < count; ++tick)
                    part.Clock(false);
                const uint8_t playedStep = part.step();
                const uint8_t playedPrescaler = part.prescaler_for_tests();
                part.AlignExternalClock(count);
                if (part.step() != playedStep || part.prescaler_for_tests() != playedPrescaler)
                {
                    std::printf("FAIL: align length %d mode %u ticks %llu step %u/%u prescaler %u/%u\n",
                                length, static_cast<unsigned>(mode),
                                static_cast<unsigned long long>(count),
                                part.step(), playedStep,
                                part.prescaler_for_tests(), playedPrescaler);
                    ++failures;
                    return;
                }
            }
        }
    }

    settings->pattern_size = 5;
    settings->seq_mode = shruthi::SEQUENCER_MODE_SEQ;
    part.Start(false);
    const uint64_t barTicks = static_cast<uint64_t>(duration) * 5 * 4;
    for (uint64_t tick = 0; tick < barTicks; ++tick)
        part.Clock(false);
    const uint8_t continuous = part.step();
    expect(legacyAlignStep(barTicks, duration) != continuous,
           "the 16-step mask disagrees with a 5-step pattern");
    part.AlignExternalClock(barTicks);
    expect(part.step() == continuous, "seek into a 5-step pattern matches continuous playback");
    expect(part.prescaler_for_tests() == 0, "bar boundary prescaler is zero");

    settings->pattern_size = 16;
    part.Start(false);
    const uint64_t sixteen = static_cast<uint64_t>(duration) * 18 + 2;
    for (uint64_t tick = 0; tick < sixteen; ++tick)
        part.Clock(false);
    const uint8_t sixteenStep = part.step();
    part.AlignExternalClock(sixteen);
    expect(part.step() == sixteenStep, "16-step alignment matches continuous playback");
    expect(part.step() == legacyAlignStep(sixteen, duration),
           "16-step alignment keeps the original mask");
    part.AlignExternalClock(0);
    expect(part.step() == 0xff && part.prescaler_for_tests() == 0,
           "zero ticks restore the pre-clock sentinel");
}

void testLiveSwingDoesNotRepeatTick()
{
    auto processor = std::make_unique<SwaraXtAudioProcessor>(avrlib_hd::SynthesisRenderer::original);
    TestPlayHead playHead;
    playHead.ppq = 320.0;
    processor->setPlayHead(&playHead);
    setInt(*processor, swaraxt::IDs::seqClockMode, 1);
    setInt(*processor, swaraxt::IDs::seqMode, shruthi::SEQUENCER_MODE_SEQ);
    setInt(*processor, swaraxt::IDs::seqSwing, 0);
    setInt(*processor, swaraxt::IDs::arpGate, 7);
    auto sequence = processor->sequenceState().snapshot();
    sequence.grooveTemplate = 0;
    sequence.length = 5;
    processor->sequenceState().store(sequence);
    processor->prepareToPlay(48000, 64);

    using Event = swaraxt::SwaraXtEngine::ClockTrace;
    struct Counts { int disputed = 0; int later = 0; } ticks;
    auto& engine = processor->engineForTests();
    engine.setClockTrace(&ticks, [](void* context, const Event& event) noexcept {
        auto& counts = *static_cast<Counts*>(context);
        if (event.kind != 0) return;
        if (event.nextTick == 7681) ++counts.disputed;
        if (event.nextTick > 7681) ++counts.later;
    });
    const auto advance = [&](int frames) {
        while (frames > 0) {
            const int count = std::min(frames, 64);
            processBlock(*processor, count);
            playHead.ppq += count / 24000.0;
            frames -= count;
        }
    };
    advance(1080);
    expect(ticks.disputed == 1, "tick 7681 is dispatched before a live Swing edit");
    setInt(*processor, swaraxt::IDs::seqSwing, 127);
    advance(2000);
    expect(ticks.disputed == 1, "a live Swing edit cannot dispatch an already played tick");
    expect(ticks.later > 0, "later ticks still dispatch after changing Swing");

    const int beforeSeek = ticks.disputed;
    setInt(*processor, swaraxt::IDs::seqSwing, 0);
    playHead.ppq = 320.0;
    advance(1080);
    expect(ticks.disputed == beforeSeek + 1, "a backward seek can dispatch the same musical tick again");
    engine.setClockTrace(nullptr, nullptr);
    processor->setPlayHead(nullptr);
    processor->releaseResources();
}

void testBoundedTransport(SwaraXtAudioProcessor& processor)
{
    TestPlayHead playHead;
    processor.setPlayHead(&playHead);
    setInt(processor, swaraxt::IDs::seqClockMode, 1);
    setInt(processor, swaraxt::IDs::seqMode, shruthi::SEQUENCER_MODE_ARP);
    setInt(processor, swaraxt::IDs::seqSwing, 127);
    auto snapshot = processor.sequenceState().snapshot();
    snapshot.grooveTemplate = 5;
    snapshot.length = 5;
    processor.sequenceState().store(snapshot);

    playHead.ppq = 4294967296.0;
    playHead.bpm = 400.0;
    const auto before = processor.engineForTests().hostClockEventCountForTests();
    processBlock(processor, 8);
    const auto extremeTicks = processor.engineForTests().hostClockEventCountForTests() - before;
    expect(extremeTicks <= 2, "maximum PPQ schedules a bounded number of clocks");

    playHead.ppq = 0.0;
    playHead.bpm = 20.0;
    juce::MidiBuffer note;
    note.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    processBlock(processor, 2400, &note);
    expect(processor.engineForTests().shruthiPart().generated_note_count_for_tests() > 0,
           "host playback owns at least one generated note");

    playHead.playing = false;
    processBlock(processor, 128);
    expect(! processor.engineForTests().shruthiPart().running(), "stop ends host sequencer playback");
    expect(processor.engineForTests().shruthiPart().generated_note_count_for_tests() == 0,
           "stop releases every generated note");

    playHead.playing = true;
    playHead.ppq = 20.0 * 4.0;
    playHead.bpm = 120.0;
    processBlock(processor, 256, &note);
    playHead.ppq = 1.5;
    processBlock(processor, 256);
    playHead.playing = false;
    processBlock(processor, 128);
    expect(processor.engineForTests().shruthiPart().generated_note_count_for_tests() == 0,
           "seek and stop leave no generated notes");
}

// An optional capture uses the real processor and keeps file I/O outside processBlock.
void capture(const std::filesystem::path& directory, int groove, int length, int amount,
             int rate, int blocks, int cycles, avrlib_hd::SynthesisRenderer renderer,
             bool host = true, bool live = false)
{
    const auto name = std::to_string(groove) + "-" + std::to_string(length) + "-"
        + std::to_string(amount) + "-" + std::to_string(rate) + "-" + std::to_string(blocks)
        + (renderer == avrlib_hd::SynthesisRenderer::hd ? "-hd" : "-original")
        + (host ? "" : "-internal") + (live ? "-live" : "");
    const auto base = directory / name;
    std::ofstream timing(base.string() + "-timing.csv");
    std::ofstream output(base.string() + "-host.f32", std::ios::binary);
    using Trace = swaraxt::SwaraXtEngine::ClockTrace;
    struct Events {
        std::vector<Trace> items;
        bool overflow = false;
    } events;
    events.items.reserve(256);
    auto p = std::make_unique<SwaraXtAudioProcessor>(renderer);
    TestPlayHead playHead;
    p->setPlayHead(&playHead);
    setInt(*p, swaraxt::IDs::seqClockMode, host ? 1 : 0);
    setInt(*p, swaraxt::IDs::seqMode, shruthi::SEQUENCER_MODE_SEQ);
    setInt(*p, swaraxt::IDs::seqSwing, amount);
    setInt(*p, swaraxt::IDs::arpGate, 7);
    setInt(*p, swaraxt::IDs::seqMidiOut, 1);
    auto snapshot = p->sequenceState().snapshot();
    snapshot.length = static_cast<uint8_t>(length);
    snapshot.grooveTemplate = static_cast<uint8_t>(groove);
    for (int step = 0; step < 16; ++step)
        snapshot.steps[static_cast<std::size_t>(step)] = static_cast<uint16_t>(0x7080 + 48 + step % 8);
    p->sequenceState().store(snapshot);
    constexpr int maxBlock = 512;
    p->prepareToPlay(rate, maxBlock);
    p->engineForTests().setClockTrace(&events, [](void* context, const Trace& event) noexcept {
        auto& buffer = *static_cast<Events*>(context);
        if (buffer.items.size() < buffer.items.capacity())
            buffer.items.push_back(event);
        else
            buffer.overflow = true;
    });
    timing << "event,sample,next_tick,host_ppq,tick_ppq,native_block,queue_depth,midi_lead,step,prescaler,note\n"
           << std::setprecision(17);
    juce::AudioBuffer<float> audio(2, maxBlock);
    juce::MidiBuffer midi;
    midi.ensureSize(4096);
    const auto total = live ? static_cast<int64_t>(8 * rate)
        : static_cast<int64_t>(rate) * (length * cycles + 16) / 8;
    const int irregular[] { 64, 128, 512, 16, 97, 256, 32, 215 };
    const int edits[] { 1080, 48000, 72000, 96000, 120000, 144000, 168000,
                        192000, 216000, 240000, 264000, 288000, 312000, 336000 };
    const char* editNames[] { "amount", "template", "length", "division", "rotation", "tempo",
        "loop", "missing-ppq", "return-ppq", "forward-seek", "stop", "restart", "internal", "host" };
    std::ofstream controls;
    if (live)
    {
        playHead.ppq = 320.0;
        controls.open(base.string() + "-controls.csv");
        controls << "host_sample,operation,ppq,bpm\n" << std::setprecision(17);
    }
    std::size_t nextEdit = 0;
    int blockIndex = 0;
    for (int64_t sample = 0; sample < total;)
    {
        midi.clear();
        if (live && nextEdit < std::size(edits) && sample == edits[nextEdit])
        {
            switch (nextEdit)
            {
                case 0: setInt(*p, swaraxt::IDs::seqSwing, 127); break;
                case 1: snapshot.grooveTemplate = 1; p->sequenceState().store(snapshot); break;
                case 2: snapshot.length = 7; p->sequenceState().store(snapshot); break;
                case 3: setInt(*p, swaraxt::IDs::arpGate, 6); break;
                case 4: snapshot.rotation = 2; p->sequenceState().store(snapshot); break;
                case 5: playHead.bpm = 90.0; break;
                case 6: playHead.ppq = 320.0; break;
                case 7: playHead.providePpq = false; break;
                case 8: playHead.providePpq = true; break;
                case 9: playHead.ppq = 333.125; break;
                case 10: playHead.playing = false; break;
                case 11: playHead.playing = true; playHead.ppq = 320.0; break;
                case 12:
                    setInt(*p, swaraxt::IDs::seqClockMode, 0);
                    midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
                    break;
                case 13: setInt(*p, swaraxt::IDs::seqClockMode, 1); break;
            }
            controls << sample << ',' << editNames[nextEdit++] << ',' << playHead.ppq << ',' << playHead.bpm << '\n';
        }
        const int requested = blocks == 0 ? irregular[blockIndex++ % 8] : blocks;
        const auto nextBoundary = live && nextEdit < std::size(edits) ? edits[nextEdit] : total;
        const int count = static_cast<int>(std::min<int64_t>(requested, nextBoundary - sample));
        if (!live)
            playHead.ppq = static_cast<double>(sample) * 2.0 / rate;
        audio.setSize(2, count, false, false, true);
        if (!host && sample == 0)
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
        events.items.clear();
        p->processBlock(audio, midi);
        for (const auto& event : events.items)
            timing << event.kind << ',' << event.sample << ',' << event.nextTick << ',' << event.ppq << ','
                   << event.tickPpq << ',' << event.nativeBlock << ',' << event.queueDepth << ','
                   << event.midiLead << ',' << event.step << ',' << event.prescaler << ',' << event.note << '\n';
        for (const auto message : midi)
        {
            const auto m = message.getMessage();
            if (m.isNoteOnOrOff())
                timing << (m.isNoteOn() ? 5 : 6) << ',' << sample + message.samplePosition
                       << ",,,,,,,,," << m.getNoteNumber() << '\n';
        }
        output.write(reinterpret_cast<const char*>(audio.getReadPointer(0)),
                     static_cast<std::streamsize>(count * sizeof(float)));
        sample += count;
        if (live && playHead.playing)
            playHead.ppq += count * playHead.bpm / (60.0 * rate);
    }
    p->engineForTests().setClockTrace(nullptr, nullptr);
    p->releaseResources();
    expect(!events.overflow && bool(timing) && bool(output), "complete timing and audio capture");
}

int captureSuite(const std::filesystem::path& directory)
{
    std::filesystem::create_directories(directory);
    using Renderer = avrlib_hd::SynthesisRenderer;
    for (int groove = 0; groove < 6; ++groove)
        capture(directory, groove, 16, 127, 48000, 0, 33, Renderer::original);
    for (const int length : { 2, 4, 5, 7 })
        capture(directory, 0, length, 127, 48000, 0, 24, Renderer::original);
    capture(directory, 0, 16, 64, 48000, 0, 16, Renderer::original);
    capture(directory, 0, 5, 127, 48000, 64, 12, Renderer::original);
    capture(directory, 0, 5, 127, 48000, 512, 12, Renderer::original);
    capture(directory, 0, 5, 127, 44100, 128, 12, Renderer::hd);
    capture(directory, 0, 5, 127, 96000, 256, 12, Renderer::hd);
    capture(directory, 0, 5, 0, 48000, 0, 12, Renderer::original);
    capture(directory, 0, 5, 127, 48000, 0, 12, Renderer::original, false);
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc == 2)
        return captureSuite(argv[1]);
    if (argc == 3 && std::string(argv[1]) == "--live")
    {
        std::filesystem::create_directories(argv[2]);
        capture(argv[2], 0, 5, 0, 48000, 64, 0, avrlib_hd::SynthesisRenderer::original, true, true);
        return failures == 0 ? 0 : 1;
    }
    testLegacyTemplateCollision();
    SwaraXtAudioProcessor processor;
    processor.prepareToPlay(48000.0, 256);
    testHostMatchesOracle(processor);
    testAlignment(processor);
    testBoundedTransport(processor);
    testLiveSwingDoesNotRepeatTick();
    processor.releaseResources();
    if (failures != 0)
    {
        std::printf("%d HOST groove checks failed\n", failures);
        return 1;
    }
    std::printf("HOST groove checks passed\n");
    return 0;
}
