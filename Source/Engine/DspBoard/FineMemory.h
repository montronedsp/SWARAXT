// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>

#include "BoardControl.h"
#include "BoardResources.h"

namespace swaraxt::board {
inline float blend(float a, float b, float f) noexcept {
    return a + (b - a) * f;
}
inline float drain(float x) noexcept {
    return std::abs(x) < 1.e-24f ? 0.f : x;
}

// Distances count back from the next write. A reset invalidates the whole
// allocation in constant time, including either side of a fractional tap.
class FineMemory {
    std::vector<float> line;
    unsigned size{}, cursor{}, age{};

public:
    void prepare(unsigned n) {
        size = n;
        line.assign(size, 0.f);
        reset();
    }
    void reset() noexcept { cursor = age = 0; }
    void push(float value) noexcept {
        line[cursor] = drain(value);
        if (++cursor == size)
            cursor = 0;
        if (age < size)
            ++age;
    }
    float back(unsigned n) const noexcept {
        if (n > age || n == 0)
            return 0;
        return line[cursor < n ? cursor + size - n : cursor - n];
    }
    float interpolate(double delay) const noexcept {
        auto n = static_cast<unsigned>(delay);
        return blend(back(n), back(n + 1), static_cast<float>(delay - n));
    }
};

inline bool ordinaryDelay(Effect p) noexcept {
    return (p >= Effect::delay && p <= Effect::delayDub) ||
           (p >= Effect::delay16 && p <= Effect::delay3_16);
}
struct DelaySetting {
    unsigned duration, decimation, gain, feedback;
    static DelaySetting from(const BoardControl& control) noexcept {
        using namespace resources;
        auto p = control.effect;
        unsigned x = control.cv1;
        if (p < Effect::delay16 || p == Effect::looper)
            return {lut_res_delay_duration[x], lut_res_delay_decimation[x],
                    lut_res_delay_filter_gain[x],
                    p == Effect::delay                                                ? 0u
                    : (p == Effect::delayFeedback || p == Effect::crushDelayFeedback) ? 85u
                                                                                      : 224u};
        unsigned k = std::clamp<unsigned>(control.tempo, 40, 240);
        if (p == Effect::delay16)
            k *= 3;
        if (p == Effect::delay12)
            k = k * 9 / 4;
        if (p == Effect::delay8)
            k = k * 3 / 2;
        k -= 40;
        return {lut_res_tap_delay_duration[k], lut_res_tap_delay_decimation[k],
                lut_res_tap_delay_filter_gain[k], x};
    }
};
} // namespace swaraxt::board
