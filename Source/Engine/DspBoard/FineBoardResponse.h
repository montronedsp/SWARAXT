// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cmath>
#include <complex>

namespace swaraxt::board {
// Match the physical v03 poles, then correct the in-band magnitude error
// of pole mapping with a short causal minimum-phase cepstral factor.
// There is no linear-phase group delay to compensate in the dry branch.
class FineBoardResponse {
    struct Section {
        double a1{}, a2{}, z1{}, z2{};
    };
    std::array<Section, 2> sections{};
    static constexpr int taps = 32;
    std::array<double, taps> fir{}, history{};

public:
    void prepare(double rate) {
        constexpr double pi = 3.141592653589793, eps2 = 0.9952623149688795;
        const double mu = std::asinh(1 / std::sqrt(eps2)) / 4;
        const double wc = 2 * pi * 19000 / rate;
        for (unsigned i = 0; i < 2; ++i) {
            const auto angle = pi * (2 * i + 1) / 8;
            auto p = std::polar(std::exp(-wc * std::sinh(mu) * std::sin(angle)),
                                wc * std::cosh(mu) * std::cos(angle));
            sections[i] = {-2 * p.real(), std::norm(p)};
        }
        // The fit has a smooth even continuation except at Nyquist.
        constexpr int bins = 512;
        std::array<double, taps> c{};
        for (int i = 0; i < bins; ++i) {
            double w = (i + .5) * pi / bins, x = w / wc, t = 8 * x * x * (x * x - 1) + 1;
            double power = (1 + eps2) / (1 + eps2 * t * t);
            auto z = std::polar(1., w);
            for (auto& s : sections)
                power *= std::norm(1. + s.a1 * z + s.a2 * z * z);
            const double level = std::log(power) / bins;
            double previous = z.real(), current = 1;
            for (auto& v : c) {
                v += level * current;
                const double next = 2 * z.real() * current - previous;
                previous = current;
                current = next;
            }
        }
        fir = {};
        fir[0] = std::exp(.5 * c[0]);
        double sum = fir[0];
        for (unsigned n = 1; n < taps; ++n) {
            for (unsigned k = 1; k <= n; ++k)
                fir[n] += k * c[k] * fir[n - k] / n;
            sum += fir[n];
        }
        double dc = 1;
        for (auto& s : sections)
            dc *= 1 + s.a1 + s.a2;
        for (auto& v : fir)
            v *= dc / sum;
        reset();
    }
    void reset() noexcept {
        history = {};
        for (auto& s : sections)
            s.z1 = s.z2 = 0;
    }
    float process(float input) noexcept {
        double x = fir[0] * input;
        for (unsigned i = taps - 1; i > 0; --i) {
            history[i] = history[i - 1];
            x += fir[i] * history[i];
        }
        history[0] = input;
        for (auto& s : sections) {
            x -= s.a1 * s.z1 + s.a2 * s.z2;
            s.z2 = s.z1;
            s.z1 = std::abs(x) < 1.e-30 ? 0 : x;
        }
        return static_cast<float>(x);
    }
};
} // namespace swaraxt::board
