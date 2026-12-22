// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <iostream>
#include <stdexcept>

#include <complex>
#include "Engine/DspBoard/FineBoardProcessor.h"

using namespace swaraxt::board;
static void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

// Offline interpolation directly against an unbounded input recording.
// Overlapping automation requests arrive faster than one two-head handoff.
static void handoffs(double fs) {
    HdDelay unit;
    unit.prepare(fs);
    BoardControl control;
    control.effect = Effect::delay;
    control.cv1 = 0;
    control.cv2 = 252;
    unit.configure(control);
    const int ramp = static_cast<int>(std::round(512 * fs / 44100));
    const int start = static_cast<int>(fs * 1.2);
    std::vector<float> recording(static_cast<size_t>(start + 4 * ramp));
    auto tap = [&](int pos, unsigned x) {
        const double seconds = resources::lut_res_delay_duration[x] *
                               resources::lut_res_delay_decimation[x] * 510. / 20000000.;
        const double frame = pos - fs * seconds;
        const int base = static_cast<int>(std::floor(frame));
        double result = 0;
        for (int i = base - 1; i <= base + 2; ++i) {
            double w = 1;
            for (int j = base - 1; j <= base + 2; ++j)
                if (i != j)
                    w *= (frame - j) / (i - j);
            result += w * recording.at(static_cast<size_t>(i));
        }
        return result;
    };
    double error = 0;
    for (size_t i = 0; i < recording.size(); ++i) {
        int n = static_cast<int>(i) - start;
        if (n == 0 || n == ramp / 4 || n == ramp / 2) {
            control.cv1 = static_cast<unsigned char>(n == 0 ? 240 : n == ramp / 4 ? 25 : 117);
            unit.configure(control);
        }
        auto x = recording[i] =
            static_cast<float>(std::sin(.361 * static_cast<double>(i)) * .35 + std::sin(.23 * static_cast<double>(i)) * .21);
        const double y = unit.process(x);
        if (n < 0)
            continue;
        const auto a = tap(static_cast<int>(i), n < ramp ? 0 : 240);
        const auto b = tap(static_cast<int>(i), n < ramp ? 240 : 117);
        const double t = n < ramp * 2 ? (n % ramp + 1.) / ramp : 1.;
        error = std::max(error, std::abs(y - (x + (a * (1. - t) + b * t) * 252 / 256)));
    }
    check(error < 1.e-6, "head crossfade trajectory or last request");
    std::cout << fs << " handoff error " << error << '\n';
}

static void ownership(double fs) {
    FineBoardProcessor board;
    board.prepare(fs);
    BoardControl c;
    c.effect = Effect::looper;
    c.cv1 = 73;
    c.cv2 = 255;
    board.configure(c);
    check(board.render(.1f) == 0, "empty loop");
    c.cv2 = 0;
    board.configure(c);
    for (int i = 0; i < fs * 1.25; ++i)
        check(board.render(.25f) == .25f, "record monitoring");
    c.cv2 = 255;
    board.configure(c);
    check(std::abs(board.render(0) - .25f) < 1.e-5f, "recorded loop");
    board.panic();
    board.configure(c);
    for (int i = 0; i < 128; ++i)
        check(board.render(.1f) == 0, "replay hold");
    c.cv2 = 173;
    board.configure(c);
    check(std::abs(board.render(0) - .25f) < 1.e-5f, "replay rearm");
    board.configure({});
    board.configure(c);
    check(board.render(0) == 0, "stale recording");

}
// Probe the raw algorithms before the separately measured reconstruction.
// Expectations use analytic echo moments, direct ROM coordinates and exact
// native tick numbers. No production phase or circular-buffer helpers.
static void character(double fs) {
    FineBoardProcessor board;
    board.prepare(fs);
    BoardControl c;
    c.cv1 = 128;
    c.cv2 = 192;
    const double ratio = fs * 510. / 20000000.;
    const double delay = resources::lut_res_comb_delays[128] * ratio;
    for (auto sign : {1, -1}) {
        c.effect = sign == 1 ? Effect::combPositive : Effect::combNegative;
        board.configure(c);
        double first = 0, moment = 0, second = 0;
        for (int n = 0; n < delay * 2.5; ++n) {
            double sample = board.render(n == 0 ? 1.f : 0.f);
            if (n > 0 && n < 1.5 * delay) {
                first += sample;
                moment += sample * n;
            } else if (n > 0)
                second += sample;
        }
        check(std::abs(first - 1.) < 1.e-6 && std::abs(moment - delay) < 1.e-4 &&
                  std::abs(second - sign * .75) < 1.e-6,
              "comb return period, polarity or gain");
    }

    c.effect = Effect::ringMod;
    board.configure(c);
    double maximum = 0;
    for (int n = 1; n <= 8192; ++n) {
        const double phase = std::fmod(n * double(resources::lut_res_phase_increment[128]) /
                                          (256. * ratio),
                                      256.);
        const auto i = static_cast<unsigned>(phase);
        const double f = phase - i;
        double sine = (1 - f) * resources::waveform_res_sine[i] +
                      f * resources::waveform_res_sine[i + 1];
        const double expected = .5 * (.25 + .75 * (sine - 128.) / 256.);
        maximum = std::max(maximum, std::abs(board.render(.5f) - expected));
    }
    check(maximum < 1.e-6, "ring modulation phase or table amplitude");

    c.effect = Effect::pitch;
    board.configure(c);
    // The unity-ratio head owns the whole wet contribution at half a
    // window. Read follows write, so frame 0 already counts as a sample.
    const int arrival = static_cast<int>(std::round(512 * ratio)) - 1;
    for (int n = 0; n < arrival * 3; ++n) {
        const double expected = n == 0 ? .25 : n == arrival ? .75 : 0.;
        check(std::abs(board.render(n == 0 ? 1.f : 0.f) - expected) < 1.e-7,
              "pitch unity-ratio head position");
    }
    std::cout << fs << " comb, pitch and ring passed, ring error " << maximum << '\n';
}

static void nativeGrid() {
    FineBoardProcessor board;
    board.prepare(20000000. / 510.);
    BoardControl c;
    c.effect = Effect::distortion;
    c.cv1 = 128;
    c.cv2 = 192;
    board.configure(c);
    for (int i = 0; i < 4095; ++i) {
        double x = i + .5;
        double fold = (resources::lut_res_fold[i] + resources::lut_res_fold[i + 1]) * .5;
        double a = .5 * (x + fold);
        auto k = static_cast<unsigned>(a);
        const double fuzz = (1 - (a - k)) * resources::lut_res_distortion[k] +
                            (a - k) * resources::lut_res_distortion[std::min(k + 1, 4095u)];
        double expected = (.25 * a + .75 * fuzz - 2048) / 2048;
        check(std::abs(board.render(static_cast<float>((x - 2048) / 2048)) - expected) < 1.e-6,
              "fold then fuzz interpolation");
    }
    c.effect = Effect::crush;
    c.cv1 = 24;
    c.cv2 = 64;
    board.configure(c);
    for (int i = 0; i < 16; ++i) {
        int sample = (i / 4) % 2 ? 19 : -19;
        int held = i < 3 ? 0 : ((i + 1) / 4) % 2 ? -24 : 16;
        check(std::abs(board.render(static_cast<float>(sample) / 2048) * 2048 - held) < 1.e-5,
              "signed crush mask and hold");
    }
    for (auto effect : {Effect::crushDelayFeedback, Effect::crushDelayDub})
        for (int x : {0, 254}) {
            board.reset();
            c.effect = effect;
            c.cv1 = static_cast<std::uint8_t>(x);
            c.cv2 = 192;
            board.configure(c);
            int tick = resources::lut_res_delay_decimation[x];
            int frames = tick * resources::lut_res_delay_duration[x];
            double feedback = effect == Effect::crushDelayFeedback ? 85. / 256 : 224. / 256;
            // Count from the first native write instant.
            for (int j = 1; j < tick; ++j)
                board.render(0);
            for (int n = 0; n <= 2 * frames + tick; ++n) {
                float v = n == 0 ? .5f : 0.f;
                double expected = 0;
                if (n >= frames && n < frames + tick)
                    expected = .375;
                if (n >= 2 * frames && n < 2 * frames + tick)
                    expected = .375 * feedback;
                check(std::abs(board.render(v) - v - expected) < 1.e-6,
                      "raw held repeat duration or feedback");
            }
        }
    std::cout << "Fold, fuzz, signed crush and both raw delays passed\n";
}

static void impulseAndStress() {
    for (double fs :
         {8000., 22050., 32000., 44100., 48000., 88200., 96000., 176400., 192000., 384000.}) {
        HdDelay line;
        line.prepare(fs);
        BoardControl c;
        c.cv2 = 255;
        double maxError = 0;
        for (int p : {6, 7, 8, 11, 12, 13, 14})
            for (int x : {0, 87, 255}) {
                c.effect = effectFromChoice(p);
                c.cv1 = static_cast<unsigned char>(x);
                c.tempo = static_cast<unsigned char>(x == 0 ? 40 : x == 87 ? 127 : 240);
                int k = c.tempo * (p == 11 ? 12 : p == 12 ? 9 : p == 13 ? 6 : 4) / 4 - 40;
                double frames = p <= 8 ? resources::lut_res_delay_duration[x] *
                                             resources::lut_res_delay_decimation[x]
                                       : resources::lut_res_tap_delay_duration[k] *
                                             resources::lut_res_tap_delay_decimation[k];
                double d = fs * (frames * 510 / 20000000.);
                int base = static_cast<int>(d);
                line.reset();
                line.configure(c);
                double dark = 0;
                for (int i = 0; i < base + 6; ++i) {
                    double h = 0;
                    if (i >= base - 1 && i <= base + 2) {
                        h = 1;
                        for (int j = base - 1; j <= base + 2; ++j)
                            if (j != i)
                                h *= (d - j) / (i - j);
                    }
                    dark = h + std::pow(.625, 44100 / fs) * (dark - h);
                    double expected = (p == 8 ? dark : h) * 255 / 256;
                    double actual = line.process(i == 0 ? 1.f : 0.f) - (i == 0 ? 1 : 0);
                    maxError = std::max(maxError, std::abs(actual - expected));
                }
            }
        check(maxError < 2.e-6, "HD delay first impulse response");
        c.effect = Effect::delay3_16;
        c.cv1 = 255;
        line.reset();
        for (int i = 0; i < fs * 4; ++i) {
            if (i % 37 == 0) {
                c.tempo = static_cast<unsigned char>(40 + (i / 37) % 201);
                line.configure(c);
            }
            float v = line.process(i < fs ? ((i / 71) % 2 ? 1.f : -1.f) : 0.f);
            check(std::isfinite(v) && std::abs(v) < 324, "time-varying feedback stress");
        }
        line.reset();
        line.configure(c);
        for (int i = 0; i < fs * 1.3; ++i)
            check(line.process(0) == 0, "HD delay reset invalidates all taps");
        std::cout << fs << " cubic peak error " << maxError << '\n';
    }
}

static void analogResponse(double rate)
{
    FineBoardResponse response;
    response.prepare(rate);
    std::vector<double> impulse(16384);
    double dc = 0.0;
    for (size_t i = 0; i < impulse.size(); ++i)
    {
        impulse[i] = response.process(i == 0 ? 1.0f : 0.0f);
        dc += impulse[i];
    }
    check(std::abs(dc - 1.0) < 1.0e-5, "Fine board response has unity DC gain");

    constexpr double pi = 3.14159265358979323846;
    constexpr double ripple = 0.9952623149688795;
    const double lower = std::min(16000.0, 0.45 * rate);
    const double upper = std::min(19100.0, 0.48 * rate);
    double lowerError = 0.0, upperError = 0.0;
    for (int band = 0; band < 2; ++band)
        for (int i = 0; i <= 192; ++i)
        {
            const double frequency = (band == 0 ? lower : upper) * i / 192.0;
            const auto rotation = std::polar(1.0, -2.0 * pi * frequency / rate);
            std::complex<double> measured {};
            for (auto sample = impulse.rbegin(); sample != impulse.rend(); ++sample)
                measured = measured * rotation + *sample;
            const double x = frequency / 19000.0;
            const double t = (x <= 1.0) ? std::cos(4.0 * std::acos(x))
                                        : std::cosh(4.0 * std::acosh(x));
            const double reference = 10.0 * std::log10((1.0 + ripple) / (1.0 + ripple * t * t));
            const double error = std::abs(20.0 * std::log10(std::abs(measured)) - reference);
            auto& peak = band == 0 ? lowerError : upperError;
            peak = std::max(peak, error);
        }
    std::cout << rate << " Fine analog magnitude error " << lowerError << " / " << upperError << " dB\n";
    check(lowerError < 0.0132 && upperError < 0.0246, "Fine analog response magnitude");
}

static void aliasRejection()
{
    static constexpr int rate = 48000;
    static constexpr double pi = 3.14159265358979323846;
    const auto amplitude = [](const std::vector<float>& audio, int frequency) {
        std::complex<double> sum {};
        double weights = 0.0;
        for (size_t i = 0; i < audio.size(); ++i)
        {
            const double window = 0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / rate);
            sum += std::polar(window, -2.0 * pi * frequency * static_cast<double>(i) / rate) * static_cast<double>(audio[i]);
            weights += window;
        }
        return 2.0 * std::abs(sum) / weights;
    };
    for (const int tone : { 997, 4000 })
    {
        HdDelay delay;
        delay.prepare(rate);
        BoardControl control;
        control.effect = Effect::delay;
        control.cv1 = 254;
        control.cv2 = 252;
        delay.configure(control);
        std::vector<float> wet(rate);
        for (int sample = 0; sample < 3 * rate; ++sample)
        {
            const float input = static_cast<float>(0.125 * std::sin(2.0 * pi * tone * sample / rate));
            const float output = delay.process(input) - input;
            if (sample >= 2 * rate)
                wet[static_cast<size_t>(sample - 2 * rate)] = output;
        }
        const double clock = 20000000.0 / (510.0 * resources::lut_res_delay_decimation[254]);
        const int fold = static_cast<int>(std::lround(std::abs(std::remainder(tone, clock))));
        double peak = 0.0;
        for (int frequency = fold - 2; frequency <= fold + 2; ++frequency)
            peak = std::max(peak, amplitude(wet, frequency));
        const auto db = 20.0 * std::log10(std::max(1.0e-15, peak));
        std::cout << "HD delay tone " << tone << " Hz fold " << fold << " Hz: " << db << " dBFS\n";
        check(amplitude(wet, tone) > 0.12 && db < -120.0, "HD delay preserves tone and rejects folded image");
    }
}

int main() {
    impulseAndStress();
    nativeGrid();
    for (double fs :
         {8000., 22050., 32000., 44100., 48000., 88200., 96000., 176400., 192000., 384000.}) {
        character(fs);
        handoffs(fs);
        ownership(fs);
        analogResponse(fs);
    }
    aliasRejection();
    HdDelay unit;
    unit.prepare(48000);
    BoardControl c;
    c.effect = Effect::delay3_16;
    c.tempo = 40;
    c.cv1 = c.cv2 = 255;
    unit.configure(c);
    // 255/256 around the longest loop needs thousands of seconds to drain.
    // Check an energy bound after eight minutes rather than infer silence.
    double peak = 0, lastPeak = 0;
    for (int i = 0; i < 48000 * 480; ++i) {
        double y = unit.process(i == 0 ? 1.f : 0.f);
        check(std::isfinite(y), "delay diverged");
        if (i > 0)
            peak = std::max(peak, std::abs(y));
        if (i > 48000 * 470)
            lastPeak = std::max(lastPeak, std::abs(y));
    }
    check(lastPeak > 0 && lastPeak < .25 * peak, "delay decay");
    std::cout << "480 second loop first peak " << peak << " last 10 s peak " << lastPeak << '\n';
}
