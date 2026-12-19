// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>
#include "avrlib/random.h"
#include "shruthi/audio_out.h"
#include "shruthi/midi_dispatcher.h"
#include "shruthi/part.h"
#include "shruthi/storage.h"
#include "shruthi/voice.h"

using Renderer = avrlib_hd::SynthesisRenderer;

static void capture(const std::string& path, Renderer mode, int shape, int note, bool factory, bool events) {
    shruthi::HostAudioRing ring(mode);
    shruthi::Part part;
    avrlib::Random random;
    shruthi::MidiDispatcher midi;
    shruthi::Storage storage;
    random.Seed(0x21);
    ring.Init();
    part.Init(ring, random, midi, storage);
    ring.Init();
    auto& p = *part.mutable_patch();
    p.osc[0].shape = shape;
    if (factory) {
        // PluginProcessor factory 0 after layout defaults, in PatchBridge units.
        p.osc[0] = {1, 0, 0, 0};
        p.osc[1] = {1, 16, -12, 12};
        p.mix_noise = p.mix_sub_osc_shape = p.filter_lfo = 0;
        p.env[0] = {0, 50, 20, 60};
        p.lfo[0] = {1, 80, 0, 0};
        p.lfo[1] = {1, 3, 0, 0};
        constexpr int routes[][3] = {{0,4,0},{19,5,0},{19,2,0},{0,3,0},
            {1,8,0},{2,8,0},{21,2,0},{21,3,0},{20,1,63},{21,1,16},{8,6,32},{0,6,16}};
        for (int i=0; i<12; ++i) {
            auto& row=p.modulation_matrix.modulation[i];
            row.source=routes[i][0]; row.destination=routes[i][1]; row.amount=routes[i][2];
        }
        p.mix_balance = 16;
        p.mix_sub_osc = 32;
        p.filter_env = 45;
        p.env[1].attack = 0;
        p.env[1].decay = 40;
        p.env[1].sustain = 100;
        p.env[1].release = 40;
    } else {
        p.osc[1].shape = 0;
        p.mix_balance = p.mix_noise = p.mix_sub_osc = 0;
        for (auto& route : p.modulation_matrix.modulation)
            if (route.destination != shruthi::MOD_DST_VCA) route.amount = 0;
    }
    if (events) {
        part.mutable_system_settings()->legato = 1;
        part.mutable_system_settings()->portamento = 42;
        part.SetHostLfoSync(0, true, 256);
    }
    part.Touch(false);
    std::ofstream audio(path + ".f32", std::ios::binary);
    std::ofstream trace(path + ".csv");
    trace << "block,event,cutoff,resonance,vca,lfo_phase,held,step\n";
    for (int block = 0; block < 1600; ++block) {
        std::string event;
        if (block == 8) { part.NoteOn(0, note, 100); event = "on"; }
        if (events) {
            if (block == 160) { part.NoteOn(0, note+7, 45); event = "legato"; }
            if (block == 350) { part.NoteOff(0, note+7); event = "fallback"; }
            if (block == 450) { part.ControlChange(1, 96); event = "cc1"; }
            if (block == 550) { part.PitchBend(10240); event = "bend"; }
            if (block == 650) { part.NoteOff(0, note); event = "off"; }
            if (block == 660) { part.NoteOn(0, note, 127); event = "retrigger"; }
            if (block == 750) { part.Start(false); event = "start"; }
            if (block >= 750 && block < 950 && block % 20 == 0) part.Clock(false);
            if (block == 950) { part.Stop(false, true); event = "stop"; }
        }
        if (block == 1000) { part.NoteOff(0, note); event = "off"; }
        part.ProcessBlock();
        float samples[40];
        if (ring.readBlockRaw(samples, 40) != 40 || ring.readable()) throw std::runtime_error("native block");
        for (float sample : samples) if (!std::isfinite(sample)) throw std::runtime_error("nonfinite");
        audio.write(reinterpret_cast<char*>(samples), sizeof samples);
        const auto& voice = part.voice();
        trace << block << ',' << event << ',' << +voice.cutoff() << ',' << +voice.resonance()
              << ',' << +voice.vca() << ',' << part.lfo_phase_for_tests(0) << ',' << part.has_held_notes()
              << ',' << +part.playback_step() << '\n';
    }
    if (!audio.flush() || !trace.flush() || part.has_held_notes()) throw std::runtime_error("capture state");
}

int main() {
    for (auto mode : {Renderer::original, Renderer::hd}) {
        const std::string prefix = mode == Renderer::hd ? "hd-" : "original-";
        for (int shape : {1, 2, 3})
            for (int note : {36, 57, 69, 84})
                capture(prefix + std::to_string(shape) + "-" + std::to_string(note), mode, shape, note, false, false);
        capture(prefix + "saw-bass", mode, 1, 36, true, false);
        capture(prefix + "articulation", mode, 1, 57, false, true);
    }
}
