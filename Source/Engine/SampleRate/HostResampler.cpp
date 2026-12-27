// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Engine/SampleRate/HostResampler.h"

#include <cmath>

namespace swaraxt {

void DcBlocker::prepare(double sampleRate) noexcept
{
    constexpr double kFallbackSampleRate = 44100.0;
    constexpr double kCutoffHz = 0.7;
    constexpr double kTwoPi = 6.28318530717958647692;
    const double validRate =
        sampleRate > 1.0 ? sampleRate : kFallbackSampleRate;
    pole_ = static_cast<float>(
        std::exp(-kTwoPi * kCutoffHz / validRate));
    reset();
}

void DcBlocker::reset(float previousInput) noexcept
{
    x1_ = previousInput;
    y1_ = 0.0f;
}

float DcBlocker::process(float sample) noexcept
{
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
    // Keep the host DC recurrence rounded at each operation.
#pragma clang fp contract(off)
#endif
    const float y = sample - x1_ + pole_ * y1_;
    x1_ = sample;
    y1_ = y;
    return y;
}

}  // namespace swaraxt
