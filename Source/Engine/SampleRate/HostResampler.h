// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace swaraxt {

// Safety-only DC blocker on the host output path (not part of Shruthi DSP).
class DcBlocker {
 public:
    void prepare(double sampleRate) noexcept;
    void reset(float previousInput = 0.0f) noexcept;
    float process(float sample) noexcept;
    bool atZero() const noexcept { return x1_ == 0.0f && y1_ == 0.0f; }

#if defined(SWARAXT_ENABLE_IDLE_CPU_TESTS)
    float poleForTests() const noexcept { return pole_; }
#endif

 private:
    // 0.7 Hz at 44.1 kHz; prepare() overwrites before processing.
    float pole_ = 0.9999002719f;
    float x1_ = 0.0f;
    float y1_ = 0.0f;
};

}  // namespace swaraxt
