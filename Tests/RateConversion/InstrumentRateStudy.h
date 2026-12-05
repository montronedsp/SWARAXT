// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Included by the existing processor capture tool after its shared helpers.
#include <chrono>
#include <numeric>
#include <vector>

namespace {
struct RateStudyPatch {
    const char* name;
    int program;
    int note;
    int balance;
    int effect;
    bool sync = false;
    bool shortEnvelope = false;
};

constexpr std::array<RateStudyPatch, 10> rateStudyPatches {{
    {"single-saw", 0, 40, 0, 0},
    {"dual-saw", 0, 40, 32, 0},
    {"resonant-bass", 9, 36, -1, 0},
    {"hd-fm", 4, 60, -1, 0},
    {"fx-comb", 0, 40, 32, 3},
    {"percussion", 7, 45, -1, 0},
    {"self-osc-filter", 10, 48, -1, 0},
    {"hard-sync", 0, 52, 48, 0, true},
    {"short-pluck", 1, 57, -1, 0, false, true},
    {"techno-staccato", 53, 36, -1, 0, false, true},
}};

void configureRatePatch(SwaraXtAudioProcessor& processor, const RateStudyPatch& patch)
{
    processor.setCurrentProgram(patch.program);
    if (patch.balance >= 0)
        setParam(processor, IDs::mixBalance, static_cast<float>(patch.balance));
    setParam(processor, IDs::dspFxProgram, static_cast<float>(patch.effect));
    if (patch.sync)
        setParam(processor, IDs::osc1Option, static_cast<float>(shruthi::OP_SYNC));
    if (patch.shortEnvelope)
    {
        setParam(processor, IDs::env2Attack, 0.0f);
        setParam(processor, IDs::env2Decay, 19.0f);
        setParam(processor, IDs::env2Sustain, 0.0f);
        setParam(processor, IDs::env2Release, 8.0f);
    }
    processor.setFilterQuality(FilterQuality::eco);
}

double quantile(const std::vector<double>& sorted, double probability)
{
    return sorted[static_cast<std::size_t>(std::ceil(probability * static_cast<double>(sorted.size() - 1)))];
}

void benchmarkRatePatch(const RateStudyPatch& patch, int rate, int block, int instances,
                        std::string_view phase, std::ostream& report)
{
    using Clock = std::chrono::steady_clock;
    constexpr int measurements = 240;
    const int warm = (rate / 3 + block - 1) / block;
    std::vector<std::unique_ptr<SwaraXtAudioProcessor>> processors;
    juce::AudioBuffer<float> audio(2, block);
    juce::MidiBuffer midi;
    midi.ensureSize(4096);
    for (int i = 0; i < instances; ++i)
    {
        auto processor = std::make_unique<SwaraXtAudioProcessor>(avrlib_hd::SynthesisRenderer::hd);
        configureRatePatch(*processor, patch);
        processor->prepareToPlay(rate, block);
        processors.push_back(std::move(processor));
    }
    const int latency = processors.front()->getLatencySamples();
    std::vector<double> times;
    times.reserve(measurements);
    float peak = 0.0f;
    for (int n = -warm; n < measurements; ++n)
    {
        const auto started = Clock::now();
        for (auto& processor : processors)
        {
            midi.clear();
            if (n == -warm && phase != "idle")
                midi.addEvent(juce::MidiMessage::noteOn(1, patch.note, juce::uint8{100}), 0);
            if (n == 0 && phase == "release")
                midi.addEvent(juce::MidiMessage::noteOff(1, patch.note), 0);
            processor->processBlock(audio, midi);
        }
        const double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - started).count();
        if (n >= 0)
        {
            times.push_back(elapsed);
            for (int i = 0; i < block; ++i)
            {
                const float sample = audio.getSample(0, i);
                if (!std::isfinite(sample)) throw std::runtime_error("nonfinite benchmark output");
                peak = std::max(peak, std::abs(sample));
            }
        }
    }
    std::sort(times.begin(), times.end());
    const double deadline = 1.e6 * block / rate;
    const auto misses = std::count_if(times.begin(), times.end(), [deadline](double t) { return t > deadline; });
    report << patch.name << ',' << rate << ',' << block << ',' << instances << ',' << phase
           << ',' << latency << ',' << quantile(times,.5) << ',' << quantile(times,.95)
           << ',' << quantile(times,.99) << ',' << times.back() << ',' << misses
           << ',' << peak << '\n';
    for (auto& processor : processors) processor->releaseResources();
}

void benchmarkRateConversion(const fs::path& out)
{
    std::ofstream report(out / "callbacks.csv");
    report << "patch,rate,block,instances,phase,latency_samples,median_us,p95_us,p99_us,max_us,deadline_misses,peak\n";
    for (int rate : {44100, 48000, 96000})
        for (int block : {64, 128, 256, 512})
            for (std::size_t patch = 0; patch < 5; ++patch)
                benchmarkRatePatch(rateStudyPatches[patch], rate, block, 1, "held", report);
    for (int instances : {1, 4, 8})
        benchmarkRatePatch(rateStudyPatches[1], 48000, 256, instances, "held", report);
    for (const auto* phase : {"idle", "release"})
        benchmarkRatePatch(rateStudyPatches[0], 48000, 256, 1, phase, report);
    if (!report) throw std::runtime_error("cannot write callback measurements");
}

void captureRateTransients(const fs::path& out)
{
    constexpr int rate = 48000, frames = 2 * rate;
    std::ofstream report(out / "transients.csv");
    std::ofstream events(out / "notes.csv");
    report << "patch,rate,frames,latency_samples,peak,dc_last_ms100,final_zero_frames\n";
    events << "patch,frame,note,velocity,on\n";
    for (const auto& patch : rateStudyPatches)
    {
        auto processor = std::make_unique<SwaraXtAudioProcessor>(avrlib_hd::SynthesisRenderer::hd);
        configureRatePatch(*processor, patch);
        processor->prepareToPlay(rate, blockSize);
        const int latency = processor->getLatencySamples();
        if (latency != static_cast<int>(std::ceil(SwaraXtEngine::outputLatencyNativeSamples(rate)
                                                * rate / SwaraXtEngine::kInternalSampleRate)))
            throw std::runtime_error("incorrect processor latency");
        juce::AudioBuffer<float> audio(2, blockSize);
        juce::MidiBuffer midi;
        midi.ensureSize(4096);
        std::vector<float> output;
        output.reserve(frames);
        constexpr std::array<int, 3> noteTimes { 2400, 10200, 18600 };
        const std::array<int, 3> pitches { patch.note, patch.note + 7, patch.note + 1 };
        const std::array<int, 3> durations { 1200, 2400, 800 };
        for (int base = 0; base < frames; base += blockSize)
        {
            const int count = std::min(frames - base, blockSize);
            audio.setSize(2, count, false, false, true);
            midi.clear();
            for (std::size_t i = 0; i < noteTimes.size(); ++i)
            {
                const int start = noteTimes[i], end = start + durations[i];
                if (start >= base && start < base + count)
                {
                    constexpr juce::uint8 velocity = 100;
                    midi.addEvent(juce::MidiMessage::noteOn(1, pitches[i], velocity), start - base);
                    events << patch.name << ',' << start << ',' << pitches[i] << ',' << int(velocity) << ",1\n";
                }
                if (end >= base && end < base + count)
                {
                    midi.addEvent(juce::MidiMessage::noteOff(1, pitches[i]), end - base);
                    events << patch.name << ',' << end << ',' << pitches[i] << ",0,0\n";
                }
            }
            processor->processBlock(audio, midi);
            for (int i = 0; i < count; ++i)
            {
                const float sample = audio.getSample(0, i);
                if (!std::isfinite(sample)) throw std::runtime_error("nonfinite transient capture");
                output.push_back(sample);
            }
        }
        float peak = 0.0f;
        for (float sample : output) peak = std::max(peak, std::abs(sample));
        const double dc = std::accumulate(output.end() - rate / 10, output.end(), 0.0) / (rate / 10);
        const auto endOfSilence = std::find_if(output.rbegin(), output.rend(), [](float x) { return x != 0.0f; });
        std::ofstream signal(out / (std::string(patch.name) + ".f32"), std::ios::binary);
        writeBytes(signal, output.data(), output.size() * sizeof(float));
        report << patch.name << ',' << rate << ',' << frames << ',' << latency << ',' << peak << ','
               << dc << ',' << std::distance(output.rbegin(),endOfSilence) << '\n';
        processor->setFilterQuality(FilterQuality::high);
        processor->setExperimentalSvfEnabled(true);
        audio.setSize(2, blockSize, false, false, true);
        for (int i = 0; i < 16; ++i) processor->processBlock(audio, midi);
        if (processor->getLatencySamples() != latency)
            throw std::runtime_error("quality/filter switches changed fixed host latency");
        processor->releaseResources();
    }
    if (!report || !events) throw std::runtime_error("cannot write transient inventory");
}
}
