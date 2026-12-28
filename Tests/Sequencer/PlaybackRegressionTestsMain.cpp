// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Plugin/PluginProcessor.h"
#include <cmath>
#include <cstdio>
namespace {
int failures = 0;
void check(bool ok, const char* message) { if (!ok) { ++failures; std::printf("FAIL: %s\n", message); } }
void set(SwaraXtAudioProcessor& p, const char* id, int value) {
    auto* a = p.getApvts().getParameter(id);
    a->setValueNotifyingHost(a->convertTo0to1(static_cast<float>(value)));
}
struct Host final : juce::AudioPlayHead {
    double ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo position; position.setBpm(240.0); position.setPpqPosition(ppq);
        position.setIsPlaying(playing); return position;
    }
};
float render(SwaraXtAudioProcessor& p, Host& host, int blocks, int midiNote = -1) {
    float peak = 0;
    for (int i = 0; i < blocks; ++i) {
        juce::AudioBuffer<float> audio(2, 128); juce::MidiBuffer midi;
        if (i == 0 && midiNote >= 0) midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(100)), 0);
        p.processBlock(audio, midi);
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < 128; ++sample) check(std::isfinite(audio.getSample(channel, sample)), "finite playback");
        peak = std::max(peak, audio.getMagnitude(0, 128));
        if (host.playing) host.ppq += 128.0 / 12000.0;
    }
    return peak;
}
void configure(SwaraXtAudioProcessor& p, Host& host) {
    p.setPlayHead(&host); p.prepareToPlay(48000, 128);
    set(p, swaraxt::IDs::seqMode, 2); set(p, swaraxt::IDs::seqClockMode, 1);
    set(p, swaraxt::IDs::arpGate, 11); set(p, swaraxt::IDs::seqGate, 100);
}
void zeroPitch() {
    for (bool tie : {false, true}) {
        SwaraXtAudioProcessor p; Host host; configure(p, host);
        auto pattern = swaraxt::SequenceState::defaultSnapshot(); pattern.length = 1;
        for (auto& step : pattern.steps) step = static_cast<uint16_t>(tie ? 0xf080 : 0x7080);
        p.sequenceState().store(pattern);
        check(render(p, host, 100) == 0.0f, "legacy pitch zero retains upstream mute semantics");
        p.setRandomNoteRange({-48, 0}); juce::Random rng(63);
        p.sequenceState().randomize(swaraxt::SequenceState::Randomize::notes, rng, p.randomNoteRange());
        const auto generated = p.sequenceState().snapshot();
        check((generated.steps[0] & 127) == 0, "randomization preserves the manually muted anchor");
        for (size_t step = 1; step < generated.steps.size(); ++step)
            check((generated.steps[step] & 127) == 1, "generated notes reserve the native mute sentinel");
        p.sequenceState().setStep(0, 0x81, 0x70);
        check(render(p, host, 100) > 0.00001f, "editing the anchor to a playable pitch wakes the sequence");
        for (int restart = 0; restart < 12; ++restart) {
            host.playing = false; render(p, host, 48);
            host.playing = true; host.ppq = 0;
            check(render(p, host, 100) > 0.00001f, "unchanged low-note pattern restarts after transport stop");
        }
    }
}
void randomizeActivePlayback()
{
    using State = swaraxt::SequenceState;
    for (uint8_t mode = 0; mode < 4; ++mode)
    {
        SwaraXtAudioProcessor processor;
        Host host;
        configure(processor, host);
        auto initial = State::defaultSnapshot();
        initial.pitchMode = mode;
        initial.freePitchReady = 1;
        initial.scaleReady = 1;
        initial.length = 5;
        initial.rotation = 2;
        for (size_t i = 0; i < initial.steps.size(); ++i)
        {
            initial.steps[i] = swaraxt::SequenceSnapshot::pack(0x80 | 60, 0x70);
            initial.freePitch[i] = swaraxt::FreeCvPitch::fromMidiNote(60);
            initial.scaleDegree[i] = 3;
        }
        processor.sequenceState().store(initial);
        check(render(processor, host, 48, 60) > 0.00001f, "Active randomization fixture produces audio");
        juce::Random random(1927);
        const auto tuning = processor.scaleRandomView();
        for (int pass = 0; pass < 16; ++pass)
        {
            const auto operation = (pass % 2 == 0 ? State::Randomize::notes : State::Randomize::sequence);
            processor.sequenceState().randomize(operation, random, {-7, 12}, State::RandomizationType::type1, &tuning);
            render(processor, host, 8);
            const auto& applied = processor.engineForTests().appliedSequenceForTests();
            check((applied.steps[0] & 127) == 60 && applied.freePitch[0] == initial.freePitch[0]
                      && applied.scaleDegree[0] == 3 && applied.pitchMode == mode,
                  "Active playback adopts randomization with a stable anchor");
        }
    }
}
void transitions() {
    SwaraXtAudioProcessor p; Host host; configure(p, host); p.setSequenceLocked(true);
    auto pattern = swaraxt::SequenceState::defaultSnapshot(); pattern.length = 4;
    for (auto& step : pattern.steps) step = 0x708c;
    p.sequenceState().store(pattern);
    check(render(p, host, 48, 60) > 0.00001f, "start held-note sequence");
    for (int iteration = 0; iteration < 128; ++iteration) {
        const auto saved = p.sequenceState().snapshot();
        p.setCurrentProgram(iteration % p.getNumPrograms());
        render(p, host, 32);
        check(p.engineForTests().shruthiPart().running(), "locked preset swap preserves running sequence");
        check(p.engineForTests().shruthiPart().has_held_notes(), "locked preset does not erase held key");
        check(saved.steps == p.sequenceState().snapshot().steps, "locked preset preserves pattern");
        host.playing = false; render(p, host, 2);
        set(p, swaraxt::IDs::seqClockMode, 0);
        render(p, host, 32);
        check(p.engineForTests().shruthiPart().running(), "stopped-host to free handoff starts held key");
        set(p, swaraxt::IDs::seqClockMode, 1); host.playing = true;
        set(p, swaraxt::IDs::seqMode, 1); render(p, host, 16);
        set(p, swaraxt::IDs::seqMode, 2); render(p, host, 16);
        check(p.engineForTests().shruthiPart().running(), "arp/seq remains running");
        p.sequenceState().store(saved); render(p, host, 16);
        check(p.engineForTests().shruthiPart().sequencer_settings().steps[0].data_[0] == swaraxt::SequenceSnapshot::dataA(saved.steps[0]), "unchanged pattern publication reaches engine");
    }
    std::puts("Completed 128 preset/lock/transport/free-host/arp-seq/unchanged-publication cycles");
}
void oldPrograms() {
    SwaraXtAudioProcessor p; Host host; configure(p, host);
    for (int i = 0; i < p.getNumPrograms(); ++i) {
        juce::String error;
        check(p.loadPresetEntry({p.getProgramName(i), {}, i, true}, error), "retained program loads");
        juce::MemoryBlock saved; p.getStateInformation(saved);
        auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
        xml->setAttribute("currentProgram", 11 + i);
        juce::MemoryBlock legacy; juce::AudioProcessor::copyXmlToBinary(*xml, legacy);
        p.setStateInformation(legacy.getData(), static_cast<int>(legacy.getSize()));
        check(p.getCurrentProgram() == i && !p.currentPresetIsUser(), "old imported index remaps by name");
        p.setCurrentProgram((i+1) % p.getNumPrograms());
        check(p.getCurrentProgram() == i, "host reassertion preserves the restored session");
    }
    for (int index : {0, 10, 51, 52, 53, 54, 55, 56, 63, 71, 72, 74, 75, 9000}) {
        set(p, swaraxt::IDs::osc1Param, 107);
        juce::MemoryBlock saved; p.getStateInformation(saved);
        auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
        xml->setAttribute("currentProgram", index);
        xml->setAttribute("presetKind", "factory");
        xml->setAttribute("presetName", "Retired patch");
        juce::MemoryBlock legacy; juce::AudioProcessor::copyXmlToBinary(*xml, legacy);
        SwaraXtAudioProcessor fresh;
        fresh.setStateInformation(legacy.getData(), static_cast<int>(legacy.getSize()));
        fresh.setCurrentProgram(1);
        check(fresh.getCurrentProgram() >= 0 && fresh.getCurrentProgram() < fresh.getNumPrograms()
              && fresh.currentPresetName() == "Retired patch"
              && fresh.getApvts().getRawParameterValue(swaraxt::IDs::osc1Param)->load() == 107.0f,
              "retired factory session retains edits and label without selecting a new sound");
    }
    const auto programCount = p.getNumPrograms();
    check(p.getProgramName(-1).isEmpty(), "negative factory program index has no name");
    check(p.getProgramName(programCount - 1).isNotEmpty(), "last factory program has a name");
    check(p.getProgramName(programCount).isEmpty(), "one past the last factory program has no name");
}
}
int main() { juce::ScopedJuceInitialiser_GUI gui; zeroPitch(); randomizeActivePlayback(); transitions(); oldPrograms();
    std::printf("PlaybackRegression: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures); return failures ? 1 : 0; }
