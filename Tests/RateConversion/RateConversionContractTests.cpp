// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Engine/Filter/ClassicHalfbandRateConverter.h"
#include "Engine/SampleRate/HybridHostResampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

namespace {
constexpr double native = 20'000'000.0 / 510.0;
constexpr double pi = 3.14159265358979323846;
using OldHost = swaraxt::PolyphaseFirResampler<256, 256, true>;
using NewHost = swaraxt::HybridHostResampler<OldHost>;
int failures = 0;

void check(bool condition, const char* message)
{
    if (!condition)
    {
        ++failures;
        std::printf("FAIL: %s\n", message);
    }
}

double db(double gain) { return 20.0 * std::log10(std::max(gain, 1e-15)); }

std::complex<double> response(const std::vector<double>& impulse, double rate, double hz)
{
    std::complex<double> sum {}, phase { 1.0 };
    const auto step = std::polar(1.0, -2 * pi * hz / rate);
    for (double sample : impulse)
    {
        sum += sample * phase;
        phase *= step;
    }
    return sum;
}

void halfband()
{
    swaraxt::PolyphaseHalfband2x filter;
    std::vector<double> impulse;
    impulse.reserve(16'384);
    for (int i = 0; i < 8192; ++i)
    {
        const auto output = filter.interpolate(i == 0 ? 1.0 : 0.0);
        impulse.insert(impulse.end(), output.begin(), output.end());
    }
    check(std::abs(std::abs(response(impulse, 2 * native, 0.0)) / 2.0 - 1.0) < 1e-12,
          "halfband DC normalization");
    double ripple = 0.0, image = 0.0;
    for (int hz = 0; hz <= 19000; hz += 50)
    {
        ripple = std::max(ripple, std::abs(db(std::abs(response(impulse, 2 * native, hz)) / 2.0)));
        image = std::max(image, std::abs(response(impulse, 2 * native, native - hz)) / 2.0);
    }
    std::printf("Halfband: %.9f dB ripple, %.5f dB image peak\n", ripple, db(image));
    check(ripple < 0.001 && db(image) < -100, "halfband protects the specified audible band");

    for (double level : {0.0, 0.3125})
    {
        filter.reset(level);
        for (int i = 0; i < 53; ++i)
            filter.interpolate(std::cos(i * 0.9));
        const double energy = filter.residualEnergy(level);
        double recovered = 0.0;
        for (int i = 0; i < 8192; ++i)
            for (double value : filter.interpolate(level))
                recovered += (value - level) * (value - level);
        check(std::abs(recovered - energy) < 1e-11, "normalized allpass state predicts complete residual energy");
    }
}

void classic()
{
    for (int factor : {1, 2, 4, 8})
    {
        swaraxt::ClassicHalfbandRateConverter filter;
        filter.prepare(factor);
        std::vector<double> impulse;
        int visits = 0;
        const auto identity = [&](float x) { ++visits; return x; };
        for (int i = 0; i < 4096; ++i)
            impulse.push_back(filter.process(i == 0 ? 1.0f : 0.0f, identity));
        check(visits == 4096 * factor, "each native sample drives the configured circuit rate exactly once per phase");
        check(!filter.tailActive(), "Classic interpolation/decimation drains after a finite excitation");
        check(std::abs(std::abs(response(impulse, native, 0.0)) - 1.0) < 1e-6,
              "Classic roundtrip has unity DC gain");
        if (factor != 1)
        {
            constexpr double hz = 100.0;
            const double delay = -std::arg(response(impulse, native, hz)) * native / (2 * pi * hz);
            std::printf("Classic %dx: %.5f native samples low-frequency delay\n", factor, delay);
            check(std::abs(delay - swaraxt::ClassicHalfbandRateConverter::kLatency) < 0.25,
                  "Eco and higher quality align to the common low-frequency match");
        }
        filter.reset();
        check(filter.process(0.0f, identity) == 0.0f, "Classic reset clears converter and fixed compensation");
    }
}

double projectedGain(const std::vector<double>& samples, double rate, double hz)
{
    std::complex<double> sum {}, phase { 1.0 };
    const auto step = std::polar(1.0, -2 * pi * hz / rate);
    const auto windowStep = std::polar(1.0, 2 * pi / static_cast<double>(samples.size() - 1));
    std::complex<double> windowPhase { 1.0 };
    double weight = 0.0;
    for (double sample : samples)
    {
        const double window = 0.5 - 0.5 * windowPhase.real();
        sum += sample * window * phase;
        weight += window;
        phase *= step;
        windowPhase *= windowStep;
    }
    return std::abs(sum * (2.0 / weight));
}

void hostStreaming()
{
    NewHost current;
    OldHost old;
    for (double rate : {8000.0, 16000.0, 32000.0, 44100.0, 48000.0, 96000.0, 384000.0})
    {
        current.setStep(native, rate);
        old.setStep(native, rate);
        for (double tone : {1000.0, 15000.0, 19000.0})
        {
            current.reset();
            old.reset();
            int input = 0;
            double error = 0.0;
            std::vector<double> output;
            const int warm = static_cast<int>(rate * .04);
            const int count = static_cast<int>(rate * .25);
            output.reserve(static_cast<std::size_t>(count));
            for (int frame = 0; frame < warm + count; ++frame)
            {
                while (current.size() < current.queueTargetSize())
                {
                    const auto value = static_cast<float>(std::sin(2 * pi * tone * input++ / native));
                    current.push(value);
                    if (rate < native) old.push(value);
                }
                check(current.hasReadableSample(), "streaming convertible output is available");
                const float value = current.readInterpolated();
                if (rate < native)
                    error = std::max(error, std::abs(static_cast<double>(value) - old.readInterpolated()));
                if (frame >= warm) output.push_back(value);
            }
            if (rate < native)
                check(error == 0.0, "below-native adaptive anti-aliasing matches the existing FIR");
            else
            {
                const double fundamental = db(projectedGain(output, rate, tone));
                const double folding = std::abs(std::remainder(native - tone, rate));
                const double image = db(projectedGain(output, rate, folding));
                std::printf("Host %.0f Hz, tone %.0f Hz: %+.6f dB gain, %.3f dB image\n", rate, tone, fundamental, image);
                check(std::abs(fundamental) < 0.002, "streaming host passband preserves gain");
                check(image < -85.0, "streaming host first image satisfies the published bound");
            }
        }
    }
}

void hostLifecycle()
{
    for (double rate : {native, 44100.0, 48000.0, 96000.0, 384000.0})
    {
        NewHost draining, reference;
        draining.setStep(native, rate);
        reference.setStep(native, rate);
        draining.reset();
        reference.reset();
        for (int n = 0; n < 45; ++n)
        {
            const float audio = static_cast<float>(std::sin(n * 0.63));
            draining.push(audio);
            reference.push(audio);
        }
        draining.beginDrain();
        int tailSamples = 0;
        double maxError = 0.0;
        while (tailSamples < 30'000 && draining.hasReadableSample())
        {
            while (!reference.hasReadableSample()) reference.push(0.0f);
            maxError = std::max(maxError,
                std::abs(static_cast<double>(draining.readInterpolated()) - reference.readInterpolated()));
            ++tailSamples;
        }
        check(tailSamples > 45 && tailSamples < 30'000 && maxError < 3e-7,
              "IIR drains against a continuous zero-input reference before FIR retirement");
        while (!reference.hasReadableSample()) reference.push(0.0f);
        check(std::abs(reference.readInterpolated()) < 2e-7f, "drain does not discard an audible sample");

        draining.reset(0.25f);
        draining.push(0.25f);
        check(draining.hasReadableSample() && draining.isConstant(0.25f), "FX terminal bias primes exact constant history");
        draining.silenceQueuedAudio();
        check(draining.hasReadableSample() && draining.readInterpolated() == 0.0f,
              "panic clears both stages and queued samples without moving the read phase");
    }
}
}

int main()
{
    halfband();
    classic();
    hostStreaming();
    hostLifecycle();
    std::printf("Rate conversion: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
