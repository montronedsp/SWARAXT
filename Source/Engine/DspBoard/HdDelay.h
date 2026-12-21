// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "FineMemory.h"

namespace swaraxt::board {
class HdDelay {
    struct Read {
        float wet, feedback;
    };
    struct Tap {
        unsigned offset{};
        float f{}, left{}, right{};
        void set(double frames) noexcept {
            offset = static_cast<unsigned>(frames);
            f = static_cast<float>(frames - offset);
            const float q = -f * (1 - f) / 6;
            left = q * (2 - f);
            right = q * (1 + f);
        }
        Read read(const FineMemory& line) const noexcept {
            const float a = line.back(offset - 1), b = line.back(offset);
            const float c = line.back(offset + 1), d = line.back(offset + 2);
            const float linear = blend(b, c, f);
            // The audible cubic may overshoot. Only convex reads recirculate.
            return {linear + (a - 2 * b + c) * left + (b - 2 * c + d) * right, linear};
        }
    };
    FineMemory memory;
    Tap current{}, next{};
    unsigned requested{}, active{}, fade{}, length{};
    double scale{};
    float mix{}, mixTarget{}, feedback{}, feedbackTarget{}, slew{};
    float plainPole{}, dubPole{}, loop{}, colour{};
    bool dub{};

public:
    void prepare(double rate) {
        scale = rate / sampleRate;
        memory.prepare(static_cast<unsigned>(std::ceil(44135 * scale)) + 4);
        length = static_cast<unsigned>(std::round(512 * rate / 44100));
        slew = static_cast<float>(44100 / (rate * 256));
        plainPole = static_cast<float>(std::pow(.125, 44100 / rate));
        dubPole = static_cast<float>(std::pow(.625, 44100 / rate));
        reset();
    }
    void reset() noexcept {
        memory.reset();
        current = next = {};
        requested = active = fade = 0;
        loop = colour = 0;
    }
    void configure(BoardControl c) noexcept {
        const auto setting = DelaySetting::from(c);
        requested = setting.duration * setting.decimation;
        mixTarget = c.cv2 / 256.f;
        feedbackTarget = static_cast<float>(setting.feedback) / 256;
        dub = c.effect == Effect::delayDub;
        if (!active) {
            active = requested;
            current.set(active * scale);
            mix = mixTarget;
            feedback = feedbackTarget;
        }
    }
    float process(float v) noexcept {
        if (!active)
            return v;
        if (!fade && requested != active) {
            active = requested;
            next.set(active * scale);
            fade = length;
        }
        auto tap = current.read(memory);
        if (fade) {
            const auto other = next.read(memory);
            const float f = 1 - static_cast<float>(--fade) / static_cast<float>(length);
            tap = {blend(tap.wet, other.wet, f), blend(tap.feedback, other.feedback, f)};
            if (!fade)
                current = next;
        }
        mix += std::clamp(mixTarget - mix, -slew, slew);
        feedback += std::clamp(feedbackTarget - feedback, -slew, slew);
        loop = drain(blend(tap.feedback, loop, dub ? dubPole : plainPole));
        if (dub)
            tap.wet = colour = drain(blend(tap.wet, colour, dubPole));
        memory.push(v + feedback * loop);
        return v + mix * tap.wet;
    }
};
} // namespace swaraxt::board
