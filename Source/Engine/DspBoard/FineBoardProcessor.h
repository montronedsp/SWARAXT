// Copyright 2011 Emilie Gillet. Desktop adaptation Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FineBoardResponse.h"
#include "FineMemory.h"
#include "HdDelay.h"

namespace swaraxt::board {
class FineBoardProcessor {
    FineMemory memory;
    HdDelay delay;
    bool hd{};
    FineBoardResponse response;
    BoardControl control{};
    DelaySetting grid{};
    unsigned recordedX{}, window{};
    double ratio{}, phase{}, step{}, clock{}, period{}, combDelay{};
    float lp{}, input{}, held{}, output{};
    bool recorded{}, hold{}, latch{};
    unsigned holdY{};

    static float curve(const std::uint16_t* table, float v) noexcept {
        const float k = std::clamp(2048.f + v * 2048.f, 0.f, 4095.f);
        const auto i = static_cast<unsigned>(k);
        return (blend(table[i], table[std::min(i + 1, 4095u)], k - static_cast<float>(i)) -
                2048.f) /
               2048.f;
    }
    unsigned ticks() noexcept {
        // At 8 kHz the fastest grid can cross at most five native instants.
        clock += ratio;
        auto n = static_cast<unsigned>(clock / period);
        clock -= n * period;
        return std::min(n, 5u);
    }
    float pitchTap(double pos) const noexcept {
        if (pos >= window)
            pos -= window;
        const auto n = static_cast<unsigned>(pos);
        return blend(memory.back(window - n),
                     memory.back(n + 1 == window ? window : window - n - 1),
                     static_cast<float>(pos - n));
    }

public:
    void prepare(double rate) {
        ratio = sampleRate / rate;
        window = 2 * static_cast<unsigned>(std::round(512 / ratio));
        memory.prepare(std::max(1280u, window + 4));
        response.prepare(rate);
        delay.prepare(rate);
        reset();
    }
    void reset() noexcept {
        memory.reset();
        delay.reset();
        hd = false;
        response.reset();
        control = {};
        grid = {};
        phase = clock = 0;
        period = 1;
        input = held = output = 0;
        recorded = hold = latch = false;
    }
    void panic() noexcept {
        if (control.effect != Effect::looper || !recorded) {
            reset();
            return;
        }
        response.reset();
        hold = true;
        latch = false;
        input = 0;
        clock = 0;
    }
    void configure(BoardControl c, bool highDefinition = true) noexcept {
        using namespace resources;
        bool useHd = ordinaryDelay(c.effect) && highDefinition;
        if (c.effect != control.effect || useHd != hd)
            reset();
        control = c;
        hd = useHd;
        if (hd) {
            delay.configure(c);
            return;
        }
        const auto p = c.effect;
        const auto x = c.cv1;
        if (p == Effect::combPositive || p == Effect::combNegative)
            combDelay = std::max(1., lut_res_comb_delays[x] / ratio);
        else if (p == Effect::ringMod)
            step = lut_res_phase_increment[x] * ratio / 256;
        else if (p == Effect::pitch)
            step = lut_res_pitch_ratio[x] / 256. - 1;
        else if (p == Effect::looper && c.cv2 >= 128) {
            if (!recorded)
                return;
            if (hold && !latch) {
                holdY = c.cv2;
                latch = true;
            }
            if (hold && holdY != c.cv2)
                hold = latch = false;
            step = lut_res_pitch_ratio[128 - (x >> 1) + (recordedX >> 1)] * ratio / (256 * period);
        } else if (p == Effect::crush || (p >= Effect::delay && p <= Effect::looper)) {
            if (p == Effect::looper) {
                recordedX = x;
                phase = 0;
                hold = latch = false;
            }
            if (p == Effect::crush)
                period = (x >> 3) + 1;
            else {
                grid = DelaySetting::from(c);
                period = grid.decimation;
                lp = static_cast<float>(1 - std::pow(1 - grid.gain / 256., ratio));
            }
            if (clock >= period)
                clock = std::nextafter(period, 0.);
        }
    }
    float render(float v) noexcept {
        using namespace resources;
        auto p = control.effect;
        float y = control.cv2 / 256.f;
        if (hd)
            return delay.process(v);
        switch (p) {
        case Effect::off:
            return v;
        case Effect::distortion: {
            float a = blend(v, curve(lut_res_fold, v), control.cv1 / 256.f);
            return blend(a, curve(lut_res_distortion, a), y);
        }
        case Effect::crush:
            if (ticks()) {
                int code = static_cast<int>(std::round(std::clamp(v * 2048.f, -2048.f, 2047.f)));
                held = static_cast<float>(code & -(1 << (control.cv2 * 12 / 256))) / 2048.f;
            }
            return held;
        case Effect::combPositive:
        case Effect::combNegative: {
            const auto tap = memory.interpolate(combDelay);
            memory.push(v + (p == Effect::combPositive ? y : -y) * tap);
            return v + tap;
        }
        case Effect::ringMod: {
            phase += step;
            phase -= 256 * std::floor(phase / 256);
            auto i = static_cast<unsigned>(phase);
            auto sine = blend(waveform_res_sine[i], waveform_res_sine[i + 1],
                              static_cast<float>(phase - i));
            return blend(v, v * (sine - 128) / 256, y);
        }
        case Effect::looper: {
            if (control.cv2 < 128) {
                input = drain(blend(input, v, lp));
                for (unsigned n = ticks(); n; --n) {
                    memory.push(input);
                    recorded = true;
                }
                return v;
            }
            if (!recorded || hold)
                return 0;
            auto i = static_cast<unsigned>(phase);
            float replay =
                blend(memory.back(grid.duration - i),
                      memory.back(i + 1 == grid.duration ? grid.duration : grid.duration - i - 1),
                      static_cast<float>(phase - i));
            phase += step;
            if (phase >= grid.duration)
                phase -= grid.duration;
            return replay;
        }
        case Effect::pitch: {
            memory.push(v);
            // Coordinates relative to the write pointer. The head nearest
            // the wrap is silent, so crossing it cannot splice the waveform.
            double other = phase + window * .5;
            if (other >= window)
                other -= window;
            float weight = static_cast<float>(2 * std::min(other, window - other) / window);
            float wet = blend(pitchTap(phase), pitchTap(other), weight);
            phase += step;
            if (phase >= window)
                phase -= window;
            if (phase < 0)
                phase += window;
            return blend(v, wet, y);
        }
        case Effect::delay:
        case Effect::delayFeedback:
        case Effect::delayDub:
        case Effect::crushDelayFeedback:
        case Effect::crushDelayDub:
        case Effect::delay16:
        case Effect::delay12:
        case Effect::delay8:
        case Effect::delay3_16: {
            bool raw = p == Effect::crushDelayFeedback || p == Effect::crushDelayDub;
            input = raw ? v : drain(blend(input, v, lp));
            for (unsigned n = ticks(); n; --n) {
                held = memory.back(grid.duration);
                memory.push(input + held * (static_cast<float>(grid.feedback) / 256));
            }
            output = raw ? held : drain(blend(output, held, lp));
            return v + y * output;
        }
        }
        return v;
    }
    float process(float v) noexcept {
        return control.effect == Effect::off ? v : response.process(render(v));
    }
};
} // namespace swaraxt::board
