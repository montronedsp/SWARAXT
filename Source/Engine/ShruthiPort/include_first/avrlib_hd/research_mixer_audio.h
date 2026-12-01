// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

namespace avrlib_hd {

// Mixer noise and the transient noise source each own a stream. Xorshift's
// upper 24 bits map uniformly onto the bipolar float input convention.
inline float ResearchNoiseSample(uint32_t& state) noexcept {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return static_cast<float>(state >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

class ResearchTransient {
 public:
  void Trigger() noexcept { counter_ = 255; }

  void Mix(uint8_t shape, float* buffer, int count, float amount) noexcept {
    for (int i = 0; i < count && counter_ != 0; ++i) {
      const float sample = Step(shape);
      const float level = amount * (gain_ / 255.0f);
      buffer[i] = buffer[i] * (1.0f - level) + sample * level;
    }
  }

 private:
  friend class HdVoice;

  float Step(uint8_t shape) noexcept {
    switch (shape) {
      case 6:  // Click.
        gain_ = counter_;
        return --counter_ < 32 ? 127.0f / 128.0f : -1.0f;
      case 7:  // Glitch.
        gain_ = counter_--;
        return ResearchNoiseSample(noise_);
      case 8:  // Blow, with the original 17-step decimation envelope.
        decimation_ = static_cast<uint8_t>(decimation_ + 2);
        if (decimation_ >= 16) {
          decimation_ = static_cast<uint8_t>(decimation_ - 17);
          held_ = ResearchNoiseSample(noise_);
          if (decimation_ == 0) {
            --counter_;
            gain_ = (counter_ & 128u) != 0 ? static_cast<uint8_t>(~counter_) : counter_;
          }
        }
        return held_;
      case 9:  // Metallic, with its intentionally wrapped counter waveform.
        --counter_;
        gain_ = counter_ >= 64 ? 255 : static_cast<uint8_t>(counter_ << 2);
        return (int(static_cast<uint8_t>(counter_ * 57)) - 128) / 128.0f;
      default:  // Pop.
        --counter_;
        gain_ = counter_ > 0 ? 255 : 0;
        return -1.0f;
    }
  }

  uint8_t counter_ = 0;
  uint8_t gain_ = 0;
  uint8_t decimation_ = 0;
  uint32_t noise_ = 0x7f4a7c15u;
  float held_ = 0.0f;
};

}  // namespace avrlib_hd
