// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace avrlib_hd {

// Independent audio phase. The 24-bit pitch increment comes from the same
// firmware lookup used by Original. The phase grid does not quantize amplitude.
class ResearchOscillator {
 public:
  enum class Wave : uint8_t { silence, saw, pulse, triangle, diagnosticSine };

  void Reset() noexcept { phase_ = 0; }

  void Render(Wave wave, uint32_t increment, uint8_t parameter,
              int count, float* out) noexcept {
    constexpr uint32_t cycle = 1u << 24;
    constexpr uint32_t mask = cycle - 1;
    constexpr double pi = 3.14159265358979323846;
    constexpr double radiansPerTick = 2.0 * pi / cycle;
    constexpr int maxHarmonics = 64;
    if (wave == Wave::silence || increment == 0 || increment >= cycle / 2) {
      phase_ = (phase_ + increment * static_cast<uint32_t>(count)) & mask;
      std::fill_n(out, count, 0.0f);
      return;
    }

    // One finite Fourier series per held control transaction. Retain only
    // partials strictly below Nyquist. A raised-cosine taper over the last
    // tenth of the band prevents a partial stepping in at Nyquist.
    const double step = static_cast<double>(increment) / cycle;
    const int harmonics = std::min(maxHarmonics, static_cast<int>(0.5 / step));
    const auto p = std::min<unsigned>(parameter, 127);
    std::array<double, maxHarmonics> cosine {};
    std::array<double, maxHarmonics> sine {};
    double mean = 0.0;
    int partials = harmonics;

    if (wave == Wave::diagnosticSine) {
      sine[0] = 1.0;
      partials = 1;
    } else {
      double corner = 0.0;
      double height = 0.0;
      if (wave == Wave::saw) {
        // Rising ramp with the firmware's threshold-dependent lift of its
        // lower segment, extended continuously across the amplitude domain.
        corner = p / 256.0;
        height = (p >> 1) / 128.0;
        mean = corner * height;
      } else if (wave == Wave::pulse) {
        // Difference of phase-shifted ramps. Retain the duty control and
        // its nominal PWM gain, without the legacy table-zone attenuation
        // or the two-sample hold. The pulse has zero cycle mean at any duty.
        corner = 0.5 - p / 256.0;
        height = p == 0 ? -2.0 : -2.0 * (192 - (p >> 1)) / 256.0;
      } else {
        // Triangle with the firmware's lower-level clip. The raised area
        // at the trough contributes this cycle mean.
        corner = p / 512.0;
        mean = 4.0 * corner * corner;
      }

      for (int n = 1; n <= partials; ++n) {
        const double frequency = n * step;
        const double taper = frequency >= 0.5 ? 0.0
            : frequency > 0.45 ? 0.5 * (1.0 + std::cos(pi * (frequency - 0.45) / 0.05))
            : 1.0;
        const double angle = 2.0 * pi * n * corner;
        if (wave == Wave::triangle) {
          cosine[n - 1] = taper * 4.0 * ((n % 2 == 0 ? 1.0 : -1.0) - std::cos(angle))
              / (pi * pi * n * n);
        } else {
          const double scale = taper / (pi * n);
          cosine[n - 1] = scale * height * std::sin(angle);
          sine[n - 1] = scale * (height * (1.0 - std::cos(angle))
                                 - (wave == Wave::saw ? 2.0 : 0.0));
        }
      }
    }

    for (int i = 0; i < count; ++i) {
      phase_ = (phase_ + increment) & mask;
      const double angle = radiansPerTick * phase_;
      const double c = std::cos(angle);
      const double s = std::sin(angle);
      double cn = c;
      double sn = s;
      double y = mean;
      for (int n = 0; n < partials; ++n) {
        y += cosine[n] * cn + sine[n] * sn;
        const double next = cn * c - sn * s;
        sn = sn * c + cn * s;
        cn = next;
      }
      out[i] = static_cast<float>(y);
    }
  }

 private:
  uint32_t phase_ = 0;
};

}  // namespace avrlib_hd
