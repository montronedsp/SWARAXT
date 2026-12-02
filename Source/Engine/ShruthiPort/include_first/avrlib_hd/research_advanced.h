// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "avrlib_hd/oscillator.h"
#include "avrlib_hd/research_renderer.h"

namespace avrlib_hd {

// Extended HD oscillators share the primary 24-bit native phase with the
// elementary R01 waves. Nonlinear synthesis in this class is oversampled
// locally, not clocked by a second control engine.
class ResearchAdvancedOscillator {
 public:
  static constexpr uint32_t syncSteps = 32;

  static void MasterWraps(uint32_t phase, uint32_t increment, int count,
                          uint8_t* resets) noexcept {
    for (int i = 0; i < count; ++i) {
      const auto advanced = phase + increment;
      resets[i] = advanced >= nativeCycle
          ? static_cast<uint8_t>(((nativeCycle - phase) * syncSteps + increment - 1) / increment)
          : 0;
      phase = advanced & nativeMask;
    }
  }

  static bool Supports(uint8_t shape) noexcept {
    return (shape >= kRealCzSaw && shape <= kRealFm)
        || (shape >= kReal8BitLand && shape <= kRealVowel);
  }

  void Reset(uint32_t seed) noexcept {
    *this = ResearchAdvancedOscillator {};
    noiseState_ = syncNoiseSeed_ = seed;
  }

  void Render(uint8_t wave, uint8_t parameter, uint8_t secondary, const OscillatorTables& tables,
              uint32_t increment, ResearchOscillator& primary, int count,
              float* output, const uint8_t* resets = nullptr) noexcept {
    if ((wave >= kRealCzSaw && wave <= kRealCzSync) || wave == kRealFm || wave == kRealVowel
        || (resets != nullptr && ((wave >= kRealSaw && wave <= kRealTriangle) || wave == kRealQuadSawPad))) {
      RenderNonlinear(wave, parameter, secondary, tables, increment, primary, count, output,
                      wave == kRealVowel ? nullptr : resets, nullptr, nullptr, 0.0f);
    } else {
      LeaveNonlinear();
      RenderNative(wave, parameter, tables, increment, primary, count, output, resets);
    }
  }

  void RenderSyncedWavetable(const uint8_t* a, const uint8_t* b, float balance,
                             uint32_t increment, ResearchOscillator& primary, int count,
                             float* output, const uint8_t* resets) noexcept {
    RenderNonlinear(kRealWavetable1, 0, 0, {}, increment, primary, count, output, resets,
                    a, b, balance);
  }

  void LeaveNonlinear() noexcept {
    decimating_ = false;
    fractionalPhase_ = 0;
  }

 private:
  static constexpr uint32_t nativeCycle = 1u << 24;
  static constexpr uint32_t nativeMask = nativeCycle - 1;
  static constexpr uint32_t substeps = syncSteps;
  static constexpr uint32_t fastCycle = nativeCycle * substeps;
  static constexpr int firSpan = 24 * substeps;
  static constexpr double pi = 3.14159265358979323846;

  static double Wrap(double phase) noexcept { return phase - std::floor(phase); }
  static double Sin(double phase) noexcept { return std::sin(2 * pi * phase); }

  float RandomBipolar() noexcept {
    noiseState_ ^= noiseState_ << 13;
    noiseState_ ^= noiseState_ >> 17;
    noiseState_ ^= noiseState_ << 5;
    return static_cast<float>(noiseState_ >> 8) * (1.0f / 8388608.0f) - 1.0f;
  }

  static double Decode(uint8_t value) noexcept {
    return (static_cast<int>(value) - 128) / 128.0;
  }

  static double ReadWave(const uint8_t* table, double phase) noexcept {
    const auto position = phase * 256.0;
    const int i = static_cast<int>(position);
    const auto a = Decode(table[i]);
    return a + (position - i) * (Decode(table[i + 1]) - a);
  }

  void RenderNative(uint8_t wave, uint8_t parameter, const OscillatorTables& tables,
                    uint32_t increment, ResearchOscillator& primary, int count,
                    float* output, const uint8_t* resets) noexcept {
    uint32_t phase = primary.phase();
    if (wave == kRealFilteredNoise) {
      // The firmware leaves the primary phase alone for this waveform.
      // Its low and high pass branches use the same admitted coefficient.
      const float coefficient = std::max(4u, (unsigned(parameter) << 2) & 255u) / 256.0f;
      for (int i = 0; i < count; ++i) {
        if (resets != nullptr && resets[i] != 0) {
          noiseState_ = syncNoiseSeed_;
        }
        const float noise = RandomBipolar();
        lowNoise_ += coefficient * (noise - lowNoise_);
        output[i] = parameter >= 64 ? noise - lowNoise_ : lowNoise_;
      }
      return;
    }

    const float step = static_cast<float>(increment) / nativeCycle;
    const unsigned spread = (((increment >> 8) * parameter) >> 13) + 1;
    const std::array<float, 3> quadStep {
        ((increment >> 8) + spread) / 65536.0f,
        ((increment >> 8) + spread * 2) / 65536.0f,
        ((increment >> 8) + spread * 3) / 65536.0f
    };
    for (int i = 0; i < count; ++i) {
      if (resets != nullptr && resets[i] != 0) {
        phase = 0;
      }
      phase = (phase + increment) & nativeMask;
      const auto top = static_cast<uint8_t>(phase >> 16);
      const auto fraction = static_cast<double>(phase) / nativeCycle;
      switch (wave) {
        case kReal8BitLand: {
          // Explicit phase-domain bitwise island.
          const auto x = (int(top) ^ (int(parameter) << 1)) & ~int(parameter);
          output[i] = static_cast<float>(Decode(static_cast<uint8_t>(x + (parameter >> 1))));
          break;
        }
        case kRealDirtyPwm:
          output[i] = top < 127 + parameter ? -1.0f : 127.0f / 128.0f;
          break;
        case kRealCrushedSine: {
          // Keep the admitted hold lengths. Interpolation between samples
          // of the source wave uses float, while sample-rate crushing is audible.
          const bool triangle = parameter > 63;
          const unsigned period = triangle ? 128u - parameter : unsigned(parameter) + 1u;
          if (++crushCounter_ >= period) {
            crushCounter_ = 0;
            const auto* table = triangle ? tables.bandlimited_triangle_0 : tables.sine;
            held_ = table != nullptr ? static_cast<float>(ReadWave(table, fraction)) : 0.0f;
          }
          output[i] = held_;
          break;
        }
        case kRealQuadSawPad: {
          auto saw = [](float t, float dt) {
            if (dt <= 0.0f || dt >= 0.5f) {
              return 0.0f;
            }
            return 2.0f * t - 1.0f - PolyBlep(t, dt);
          };
          float value = saw(static_cast<float>(fraction), step);
          for (int lane = 0; lane < 3; ++lane) {
            quadPhase_[lane] = static_cast<float>(Wrap(quadPhase_[lane] + quadStep[lane]));
            value += saw(quadPhase_[lane], quadStep[lane]);
          }
          output[i] = 0.25f * value;
          break;
        }
        default:
          output[i] = 0.0f;
          break;
      }
    }
    primary.set_phase(phase);
  }

  void UpdateVowel(uint8_t parameter, const OscillatorTables& tables) noexcept {
    vowelUpdate_ = (vowelUpdate_ + 1) & 3;
    if (vowelUpdate_ != 0 || tables.vowel_data == nullptr) {
      return;
    }
    const auto* a = tables.vowel_data + 7 * (parameter >> 4);
    const auto* b = a + 7;
    const auto mix = parameter & 15u;
    auto interpolate = [mix](uint8_t x, uint8_t y) { return x * (15 - mix) + y * mix; };
    for (int i = 0; i < 3; ++i) {
      // The formant advances at half the native rate in the source.
      formantStep_[i] = interpolate(a[i], b[i]) * (8.0 / (65536.0 * 2 * substeps));
      formantAmp_[i] = std::min(15.0, interpolate(a[i + 3], b[i + 3]) / 16.0);
    }
    vowelBreath_ = avrlib::SignedByteFromBits(
        static_cast<uint8_t>(interpolate(a[6], b[6]) >> 4));
  }

  static double Formant(const uint8_t* table, double phase, double amplitude) noexcept {
    if (table == nullptr) {
      return 0.0;
    }
    const double position = phase * 16;
    const auto row = static_cast<int>(position);
    const auto column = static_cast<int>(amplitude);
    const auto nextColumn = std::min(15, column + 1);
    auto at = [&](int rowIndex) {
      const auto ix = (rowIndex & 15) * 16;
      const auto left = avrlib::SignedByteFromBits(table[ix + column]);
      const auto right = avrlib::SignedByteFromBits(table[ix + nextColumn]);
      return left + (amplitude - column) * (right - left);
    };
    const auto lower = at(row);
    return lower + (position - row) * (at(row + 1) - lower);
  }

  void RenderNonlinear(uint8_t wave, uint8_t parameter, uint8_t secondary,
                       const OscillatorTables& tables, uint32_t increment,
                       ResearchOscillator& primary, int count, float* output,
                       const uint8_t* resets, const uint8_t* waveA, const uint8_t* waveB,
                       float blend) noexcept {
    const bool vowel = wave == kRealVowel;
    const bool fm = wave == kRealFm;
    const double depth = parameter / 256.0;
    const double ratio = fm && tables.fm_frequency_ratios != nullptr
        ? tables.fm_frequency_ratios[std::clamp(int(secondary) - 12, 0, 24)] / 256.0
        : (1.0 + parameter / 8.0) * (wave == kRealCzPulse ? 2 : 1);
    const auto mainIncrement = vowel ? (increment & ~255u) / 2 : increment;
    const double secondaryStep = ratio * mainIncrement / fastCycle;
    const bool usesSecondary = fm || (wave >= kRealCzReso && wave <= kRealCzSync);
    const auto spread = (((increment >> 8) * parameter) >> 13) + 1;
    uint32_t phase = primary.phase() * substeps + fractionalPhase_;
    if (vowel) {
      UpdateVowel(parameter, tables);
    }
    if (!decimating_) {
      history_.fill(0.0f);
      cursor_ = 0;
      decimating_ = true;
    }

    for (int i = 0; i < count; ++i) {
      if (vowel && (i & 1) == 0) {
        vowelJitter_ = RandomBipolar() * vowelBreath_ / 512.0;
      }
      for (uint32_t j = 0; j < substeps; ++j) {
        const bool syncReset = resets != nullptr && resets[i] == j + 1;
        const uint32_t previous = phase;
        phase = syncReset ? 0u : (phase + mainIncrement) & (fastCycle - 1);
        const double t = static_cast<double>(phase) / fastCycle;
        if (usesSecondary) {
          if (!syncReset && phase < previous && !fm) {
            secondaryPhase_ = wave == kRealCzPulse ? 0.5 : 0.0;
          }
          secondaryPhase_ = Wrap(secondaryPhase_ + secondaryStep);
        }
        double value = 0.0;
        switch (wave) {
          case kRealSaw: {
            const double level = t < parameter / 256.0 ? (parameter >> 1) / 128.0 : 0.0;
            value = 2 * t - 1 + level;
            break;
          }
          case kRealSquare: {
            const double duty = 0.5 - parameter / 256.0;
            const double gain = parameter == 0 ? 1.0 : (192 - (parameter >> 1)) / 256.0;
            value = 2 * gain * (duty - (t < duty ? 1.0 : 0.0));
            break;
          }
          case kRealTriangle:
            value = std::max(1.0 - std::abs(4 * t - 2), parameter / 128.0 - 1);
            break;
          case kRealQuadSawPad:
            value = t;
            for (int lane = 0; lane < 3; ++lane) {
              quadPhase_[lane] = static_cast<float>(Wrap(quadPhase_[lane]
                  + ((increment >> 8) + (lane + 1) * spread) / (65536.0 * substeps)));
              value += quadPhase_[lane];
            }
            value = 0.5 * value - 1.0;
            break;
          case kRealWavetable1:
            if (waveA != nullptr && waveB != nullptr) {
              const auto left = ReadWave(waveA, t * 0.5);
              const auto right = ReadWave(waveB, t * 0.5);
              value = left + blend * (right - left);
            }
            break;
          case kRealCzSaw:
            value = Sin(t + 2 * depth * (std::min(8 * t, 1.0) - t));
            break;
          case kRealCzReso:
            value = (1 + Sin(secondaryPhase_)) * (1 - t) - 1;
            break;
          case kRealCzTriangle:
            value = (1 + Sin(secondaryPhase_)) * (1 - std::abs(2 * t - 1)) - 1;
            break;
          case kRealCzPulse:
            value = (1.5 + 0.5 * Sin(secondaryPhase_)) * std::clamp(2 - 4 * t, 0.0, 1.0) - 1;
            break;
          case kRealCzSync:
            value = t < 0.5 ? Sin(secondaryPhase_) : 0.0;
            break;
          case kRealFm:
            value = Sin(t + depth * (1 + Sin(secondaryPhase_)));
            break;
          case kRealVowel: {
            const auto jittered = Wrap(t + vowelJitter_);
            if (jittered < previousVowelPhase_) {
              formantPhase_.fill(0.0);
            }
            previousVowelPhase_ = jittered;
            double sum = 0;
            for (int f = 0; f < 3; ++f) {
              formantPhase_[f] = Wrap(formantPhase_[f] + formantStep_[f]);
              sum += Formant(f == 2 ? tables.formant_square : tables.formant_sine,
                             formantPhase_[f], formantAmp_[f]);
            }
            value = std::clamp(sum * (1.0 - t) * (4.0 / 128), -1.0, 127.0 / 128);
            break;
          }
          default:
            break;
        }
        history_[cursor_] = static_cast<float>(value);
        cursor_ = (cursor_ + 1u) & (history_.size() - 1);
      }
      output[i] = Decimate();
    }
    fractionalPhase_ = phase % substeps;
    primary.set_phase(phase / substeps);
  }

  float Decimate() const noexcept {
    const auto last = cursor_ + history_.size() - 1;
    const auto mask = history_.size() - 1;
    float sum = fir_[firSpan / 2] * history_[(last - firSpan / 2) & mask];
    for (std::size_t i = 0; i < firSpan / 2; ++i) {
      sum += fir_[i] * (history_[(last - i) & mask] + history_[(last - firSpan + i) & mask]);
    }
    return sum;
  }

  // DC-normalized, symmetric Blackman-windowed sinc. Passband edge starts
  // rolling off toward 0.4 cycles per native sample before decimation.
  inline static constexpr std::array<float, firSpan / 2 + 1> fir_ {{
      1.094061655e-20f, -4.868212169e-09f, -1.983283497e-08f, -4.516451918e-08f, -8.076636331e-08f,
      -1.261677803e-07f, -1.805237859e-07f, -2.426197873e-07f, -3.108818956e-07f, -3.833927259e-07f,
      -4.579125905e-07f, -5.319059346e-07f, -6.025728027e-07f, -6.668850716e-07f, -7.216271281e-07f,
      -7.634406172e-07f, -7.888728391e-07f, -7.944283226e-07f, -7.766230622e-07f, -7.320408653e-07f,
      -6.573912213e-07f, -5.495680730e-07f, -4.057088491e-07f, -2.232530910e-07f, 3.428142590e-21f,
      2.658357834e-07f, 5.755708531e-07f, 9.300028476e-07f, 1.329364069e-06f, 1.773279562e-06f,
      2.260730292e-06f, 2.790022008e-06f, 3.358760366e-06f, 3.963832829e-06f, 4.601397815e-06f,
      5.266881507e-06f, 5.954982681e-06f, 6.659685855e-06f, 7.374282958e-06f, 8.091403685e-06f,
      8.803054601e-06f, 9.500666972e-06f, 1.017515324e-05f, 1.081697198e-05f, 1.141620097e-05f,
      1.196261820e-05f, 1.244579020e-05f, 1.285516723e-05f, 1.318018476e-05f, 1.341037046e-05f,
      1.353545599e-05f, 1.354549270e-05f, 1.343097033e-05f, 1.318293780e-05f, 1.279312483e-05f,
      1.225406361e-05f, 1.155920912e-05f, 1.070305702e-05f, 9.681257961e-06f, 8.490727013e-06f,
      7.129747035e-06f, 5.598064761e-06f, 3.896978383e-06f, 2.029415461e-06f, -2.630005883e-20f,
      -2.184892384e-06f, -4.517092271e-06f, -6.986608179e-06f, -9.581613121e-06f, -1.228844680e-05f,
      -1.509163411e-05f, -1.797392056e-05f, -2.091632506e-05f, -2.389821042e-05f, -2.689737173e-05f,
      -2.989014277e-05f, -3.285152017e-05f, -3.575530530e-05f, -3.857426323e-05f, -4.128029845e-05f,
      -4.384464634e-05f, -4.623807973e-05f, -4.843112926e-05f, -5.039431650e-05f, -5.209839836e-05f,
      -5.351462123e-05f, -5.461498318e-05f, -5.537250247e-05f, -5.576149032e-05f, -5.575782598e-05f,
      -5.533923178e-05f, -5.448554611e-05f, -5.317899181e-05f, -5.140443771e-05f, -4.914965076e-05f,
      -4.640553640e-05f, -4.316636469e-05f, -3.942997972e-05f, -3.519798980e-05f, -3.047593634e-05f,
      -2.527343881e-05f, -1.960431386e-05f, -1.348666639e-05f, -6.942950697e-06f, 7.785070272e-20f,
      7.310977357e-06f, 1.495443628e-05f, 2.289056909e-05f, 3.107541635e-05f, 3.946101509e-05f,
      4.799558468e-05f, 5.662375060e-05f, 6.528680584e-05f, 7.392300945e-05f, 8.246792138e-05f,
      9.085477265e-05f, 9.901486917e-05f, 1.068780277e-04f, 1.143730415e-04f, 1.214281739e-04f,
      1.279716764e-04f, 1.339323286e-04f, 1.392399965e-04f, 1.438262065e-04f, 1.476247298e-04f,
      1.505721739e-04f, 1.526085777e-04f, 1.536780045e-04f, 1.537291287e-04f, 1.527158121e-04f,
      1.505976642e-04f, 1.473405825e-04f, 1.429172661e-04f, 1.373077009e-04f, 1.304996077e-04f,
      1.224888520e-04f, 1.132798083e-04f, 1.028856761e-04f, 9.132874219e-05f, 7.864058641e-05f,
      6.486222608e-05f, 5.004419648e-05f, 3.424656400e-05f, 1.753886958e-05f, -1.677074267e-19f,
      -1.828201439e-05f, -3.721027698e-05f, -5.667937780e-05f, -7.657582223e-05f, -9.677853508e-05f,
      -1.171594392e-04f, -1.375841067e-04f, -1.579124811e-04f, -1.779996673e-04f, -1.976967862e-04f,
      -2.168518897e-04f, -2.353109315e-04f, -2.529187900e-04f, -2.695203347e-04f, -2.849615329e-04f,
      -2.990905885e-04f, -3.117591054e-04f, -3.228232693e-04f, -3.321450381e-04f, -3.395933345e-04f,
      -3.450452306e-04f, -3.483871168e-04f, -3.495158446e-04f, -3.483398363e-04f, -3.447801499e-04f,
      -3.387714922e-04f, -3.302631695e-04f, -3.192199678e-04f, -3.056229533e-04f, -2.894701854e-04f,
      -2.707773329e-04f, -2.495781879e-04f, -2.259250674e-04f, -1.998890987e-04f, -1.715603813e-04f,
      -1.410480198e-04f, -1.084800251e-04f, -7.400307754e-05f, -3.778215180e-05f, 3.001399750e-19f,
      3.914350714e-05f, 7.943218138e-05f, 1.206344590e-04f, 1.625044816e-04f, 2.047833130e-04f,
      2.472002874e-04f, 2.894744833e-04f, 3.313163183e-04f, 3.724292551e-04f, 4.125116123e-04f,
      4.512584692e-04f, 4.883636553e-04f, 5.235218119e-04f, 5.564305154e-04f, 5.867924474e-04f,
      6.143175995e-04f, 6.387254976e-04f, 6.597474315e-04f, 6.771286734e-04f, 6.906306711e-04f,
      7.000331982e-04f, 7.051364465e-04f, 7.057630434e-04f, 7.017599786e-04f, 6.930004242e-04f,
      6.793854312e-04f, 6.608454891e-04f, 6.373419320e-04f, 6.088681770e-04f, 5.754507834e-04f,
      5.371503169e-04f, 4.940620104e-04f, 4.463162082e-04f, 3.940785861e-04f, 3.375501380e-04f,
      2.769669228e-04f, 2.125995673e-04f, 1.447525187e-04f, 7.376304781e-05f, -4.679009061e-19f,
      -7.613770370e-05f, -1.542228127e-04f, -2.338017355e-04f, -3.143967641e-04f, -3.955085268e-04f,
      -4.766186577e-04f, -5.571926727e-04f, -6.366830384e-04f, -7.145324170e-04f, -7.901770729e-04f,
      -8.630504207e-04f, -9.325866966e-04f, -9.982247300e-04f, -1.059411795e-03f, -1.115607519e-03f,
      -1.166287817e-03f, -1.210948840e-03f, -1.249110899e-03f, -1.280322337e-03f, -1.304163343e-03f,
      -1.320249646e-03f, -1.328236097e-03f, -1.327820089e-03f, -1.318744795e-03f, -1.300802203e-03f,
      -1.273835915e-03f, -1.237743688e-03f, -1.192479694e-03f, -1.138056480e-03f, -1.074546600e-03f,
      -1.002083905e-03f, -9.208644730e-04f, -8.311471596e-04f, -7.332537629e-04f, -6.275687838e-04f,
      -5.145387774e-04f, -3.946712873e-04f, -2.685333586e-04f, -1.367496294e-04f, 6.501807554e-19f,
      1.409831142e-04f, 2.854179405e-04f, 4.324769079e-04f, 5.812905949e-04f, 7.309520504e-04f,
      8.805214713e-04f, 1.029031216e-03f, 1.175491127e-03f, 1.318894149e-03f, 1.458222196e-03f,
      1.592452252e-03f, 1.720562673e-03f, 1.841539646e-03f, 1.954383771e-03f, 2.058116748e-03f,
      2.151788093e-03f, 2.234481882e-03f, 2.305323454e-03f, 2.363486048e-03f, 2.408197317e-03f,
      2.438745696e-03f, 2.454486559e-03f, 2.454848148e-03f, 2.439337204e-03f, 2.407544295e-03f,
      2.359148758e-03f, 2.293923265e-03f, 2.211737936e-03f, 2.112563991e-03f, 1.996476890e-03f,
      1.863658957e-03f, 1.714401425e-03f, 1.549105917e-03f, 1.368285305e-03f, 1.172563960e-03f,
      9.626773584e-04f, 7.394710427e-04f, 5.038989250e-04f, 2.570209335e-04f, -8.160580162e-19f,
      -2.659016079e-04f, -5.393265998e-04f, -8.188276102e-04f, -1.102872765e-03f, -1.389851843e-03f,
      -1.678083020e-03f, -1.965820146e-03f, -2.251260552e-03f, -2.532553330e-03f, -2.807808055e-03f,
      -3.075103916e-03f, -3.332499190e-03f, -3.578041044e-03f, -3.809775580e-03f, -4.025758101e-03f,
      -4.224063525e-03f, -4.402796900e-03f, -4.560103963e-03f, -4.694181679e-03f, -4.803288707e-03f,
      -4.885755738e-03f, -4.939995628e-03f, -4.964513291e-03f, -4.957915278e-03f, -4.918918983e-03f,
      -4.846361434e-03f, -4.739207605e-03f, -4.596558192e-03f, -4.417656817e-03f, -4.201896599e-03f,
      -3.948826063e-03f, -3.658154324e-03f, -3.329755536e-03f, -2.963672543e-03f, -2.560119733e-03f,
      -2.119485038e-03f, -1.642331089e-03f, -1.129395487e-03f, -5.815901895e-04f, 9.325647504e-19f,
      6.141198321e-04f, 1.259346911e-03f, 1.934095875e-03f, 2.636623452e-03f, 3.365034367e-03f,
      4.117288081e-03f, 4.891206333e-03f, 5.684481456e-03f, 6.494685427e-03f, 7.319279605e-03f,
      8.155625125e-03f, 9.000993887e-03f, 9.852580090e-03f, 1.070751226e-02f, 1.156286570e-02f,
      1.241567532e-02f, 1.326294878e-02f, 1.410167982e-02f, 1.492886183e-02f, 1.574150149e-02f,
      1.653663241e-02f, 1.731132876e-02f, 1.806271884e-02f, 1.878799830e-02f, 1.948444335e-02f,
      2.014942342e-02f, 2.078041356e-02f, 2.137500635e-02f, 2.193092334e-02f, 2.244602577e-02f,
      2.291832485e-02f, 2.334599117e-02f, 2.372736351e-02f, 2.406095676e-02f, 2.434546903e-02f,
      2.457978796e-02f, 2.476299601e-02f, 2.489437494e-02f, 2.497340921e-02f, 2.499978850e-02f
  }};

  double secondaryPhase_ = 0.0;
  std::array<float, 3> quadPhase_ {};
  uint32_t noiseState_ = 0x9e3779b9u;
  uint32_t syncNoiseSeed_ = 0x9e3779b9u;
  uint32_t fractionalPhase_ = 0;
  float lowNoise_ = 0.0f;
  unsigned crushCounter_ = 0;
  float held_ = 0.0f;
  unsigned vowelUpdate_ = 0;
  int vowelBreath_ = 0;
  double vowelJitter_ = 0.0;
  double previousVowelPhase_ = 0.0;
  std::array<double, 3> formantPhase_ {}, formantStep_ {}, formantAmp_ {};
  std::array<float, 1024> history_ {};
  std::size_t cursor_ = 0;
  bool decimating_ = false;
};

}  // namespace avrlib_hd
