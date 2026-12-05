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
  static constexpr int maxHarmonics = 64;
  static constexpr int wavetableStride = 129;

  struct WaveFrame {
    const uint8_t* source = nullptr;
    std::array<double, maxHarmonics> cosine {};
    std::array<double, maxHarmonics> sine {};
    double mean = 0.0;
  };

  template <std::size_t count>
  static std::array<WaveFrame, count> AnalyzeWavetableBank(const uint8_t* source) noexcept {
    std::array<WaveFrame, count> bank {};
    for (std::size_t i = 0; i < count; ++i)
      Analyze(source + i * wavetableStride, bank[i]);
    return bank;
  }

  void Reset() noexcept {
    phase_ = 0;
    InvalidateWavetables();
  }

  void InvalidateWavetables() noexcept {
    for (auto& frame : frames_) {
      frame.source = nullptr;
    }
  }

  uint32_t phase() const noexcept { return phase_; }
  void set_phase(uint32_t phase) noexcept { phase_ = phase & (cycle - 1); }
  void AdvancePhase(uint32_t increment, int count) noexcept {
    set_phase(phase_ + increment * static_cast<uint32_t>(count));
  }

  void RenderWavetable(const uint8_t* a, const uint8_t* b, float balance,
                       uint32_t increment, int count, float* out,
                       const WaveFrame* analyzedA = nullptr,
                       const WaveFrame* analyzedB = nullptr) noexcept {
    if (a == nullptr || b == nullptr || increment == 0 || increment >= cycle / 2) {
      Render(Wave::silence, increment, 0, count, out);
      return;
    }
    const auto& left = analyzedA != nullptr ? *analyzedA : Analyze(a, frames_[0]);
    const auto& right = a == b ? left
        : (analyzedB != nullptr ? *analyzedB : Analyze(b, frames_[1]));
    const double mix = balance;
    const double step = static_cast<double>(increment) / cycle;
    const int partials = std::min(maxHarmonics, static_cast<int>(0.5 / step));
    std::array<double, maxHarmonics> cosine {};
    std::array<double, maxHarmonics> sine {};
    for (int n = 0; n < partials; ++n) {
      const auto taper = BandGain((n + 1) * step);
      cosine[n] = taper * (left.cosine[n] + mix * (right.cosine[n] - left.cosine[n]));
      sine[n] = taper * (left.sine[n] + mix * (right.sine[n] - left.sine[n]));
    }
    RenderSeries(increment, count, out, left.mean + mix * (right.mean - left.mean),
                 cosine, sine, partials);
  }

  void RenderSub(uint8_t shape, uint32_t increment, int count, float* out) noexcept {
    if (shape >= 3) {
      increment >>= 1;
      shape -= 3;
    }
    if (shape < 2) {
      Render(shape == 0 ? Wave::pulse : Wave::triangle, increment, 0, count, out);
      // The triangle starts at the top of its range in the firmware.
      if (shape == 1) {
        for (int i = 0; i < count; ++i) {
          out[i] = -out[i];
        }
      }
      return;
    }
    if (increment == 0 || increment >= cycle / 2) {
      Render(Wave::silence, increment, 0, count, out);
      return;
    }
    const double step = static_cast<double>(increment) / cycle;
    const auto harmonics = std::min(maxHarmonics, static_cast<int>(0.5 / step));
    std::array<double, maxHarmonics> cosine {}, sine {};
    for (int n = 1; n <= harmonics; ++n) {
      const auto angle = pi * n * 0.5;
      const auto scale = -2.0 * BandGain(n * step) / (pi * n);
      cosine[n - 1] = scale * std::sin(angle);
      sine[n - 1] = scale * (1.0 - std::cos(angle));
    }
    RenderSeries(increment, count, out, 0.5, cosine, sine, harmonics);
  }

  void Render(Wave wave, uint32_t increment, uint8_t parameter,
              int count, float* out) noexcept {
    if (wave == Wave::silence || increment == 0 || increment >= cycle / 2) {
      phase_ = (phase_ + increment * static_cast<uint32_t>(count)) & (cycle - 1);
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
        const double taper = BandGain(frequency);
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

    RenderSeries(increment, count, out, mean, cosine, sine, partials);
  }

 private:
  static constexpr uint32_t cycle = 1u << 24;
  static constexpr double pi = 3.14159265358979323846;
  static double BandGain(double frequency) noexcept {
    return frequency >= 0.5 ? 0.0
        : frequency > 0.45 ? 0.5 * (1.0 + std::cos(pi * (frequency - 0.45) / 0.05))
        : 1.0;
  }

  static const WaveFrame& Analyze(const uint8_t* source, WaveFrame& frame) noexcept {
    if (source == frame.source) {
      return frame;
    }
    constexpr int knots = 128;
    std::array<double, knots> amplitudes {};
    double sum = 0.0;
    for (int i = 0; i < knots; ++i) {
      amplitudes[i] = (static_cast<int>(source[i]) - 128) / 128.0;
      sum += amplitudes[i];
    }
    frame.mean = sum / knots;
    for (int n = 1; n <= maxHarmonics; ++n) {
      const double angle = 2 * pi * n / knots;
      const double c = std::cos(angle), s = std::sin(angle);
      double ci = 1.0, si = 0.0;
      double real = 0.0, imaginary = 0.0;
      for (double amplitude : amplitudes) {
        real += amplitude * ci;
        imaginary += amplitude * si;
        const double next = ci * c - si * s;
        si = si * c + ci * s;
        ci = next;
      }
      // A periodic piecewise-linear interpolation is a triangular
      // reconstruction kernel, so its Fourier response is sinc squared.
      const double sinc = std::sin(angle * 0.5) / (angle * 0.5);
      const double scale = (2.0 / knots) * sinc * sinc;
      frame.cosine[n - 1] = real * scale;
      frame.sine[n - 1] = imaginary * scale;
    }
    frame.source = source;
    return frame;
  }

  void RenderSeries(uint32_t increment, int count, float* out, double mean,
                    const std::array<double, maxHarmonics>& cosine,
                    const std::array<double, maxHarmonics>& sine, int partials) noexcept {
    constexpr double radiansPerTick = 2 * pi / cycle;
    for (int i = 0; i < count; ++i) {
      phase_ = (phase_ + increment) & (cycle - 1);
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

  uint32_t phase_ = 0;
  std::array<WaveFrame, 2> frames_ {};
};

}  // namespace avrlib_hd
