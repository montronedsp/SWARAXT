// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
// Shruthi groove arithmetic and the tempo-preserving HOST timeline.
// The scale of the gap after clock k is the swing sampled at that clock,
// before Part::Clock() advances the step. Step starts at 0xff and production
// masks the LUT index with 0x0f, so the first gap reads entry 15.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace swaraxt::groove {

// Signed Shruthi groove LUTs (resources.cc, shruthi-1 56bfe78).
inline constexpr int kLut[6][16] = {
    { 127, 127, -127, -127, 127, 127, -127, -127, 127, 127, -127, -127, 127, 127, -127, -127 },
    { 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127, 127, -127 },
    { -63, -63, 127, 0, -127, 0, 0, 88, 0, 0, 88, -50, -88, 0, 88, 0 },
    { 19, 44, 93, -4, 32, -53, -90, -127, 117, 32, -102, -53, 105, -53, 93, -53 },
    { 88, -101, 107, -95, 88, -88, 50, -38, 65, -88, 101, -95, 101, -127, 63, -31 },
    { 70, -84, 84, -112, 84, -98, 112, -98, 54, -70, 127, -84, 127, -112, 84, -84 }
};

// floor(lut * amount / 512): S8U8MulShift8 then an arithmetic >> 1.
inline constexpr int swing(int lutEntry, int amount) noexcept
{
    const int product = lutEntry * amount;
    if (product >= 0)
        return product / 512;
    return -((-product + 511) / 512);
}

// Clock-period numerator. The firmware threshold byte is this value;
// a straight clock is 128.
inline constexpr int scaleNum(int groove, int index, int amount) noexcept
{
    return 128 + swing(kLut[groove][index], amount);
}

// LUT index sampled at clock `interval` (the gap that follows that clock).
// clocksPerStep >= 1, length in 1..16.
inline int intervalIndex(std::uint64_t interval, int length, int clocksPerStep) noexcept
{
    if (interval == 0)
        return 15;
    const auto step = (interval - 1) / static_cast<std::uint64_t>(clocksPerStep);
    return static_cast<int>(step % static_cast<std::uint64_t>(length));
}

// Unnormalized firmware-weighted baseline retained for timing comparisons.
// Straight time is 128 units per clock.
inline std::int64_t unitsBeforeTick(std::uint64_t tick, int length, int clocksPerStep,
                                    int groove, int amount) noexcept
{
    if (tick == 0)
        return 0;
    std::int64_t sum = scaleNum(groove, 15, amount);
    if (tick == 1)
        return sum;

    const std::uint64_t count = tick - 1;
    const auto group = static_cast<std::uint64_t>(length) * static_cast<std::uint64_t>(clocksPerStep);
    const std::uint64_t cycles = count / group;
    const std::uint64_t remainder = count % group;

    std::int64_t cycle = 0;
    for (int index = 0; index < length; ++index)
        cycle += static_cast<std::int64_t>(clocksPerStep) * scaleNum(groove, index, amount);
    sum += static_cast<std::int64_t>(cycles) * cycle;

    const int fullSteps = static_cast<int>(remainder / static_cast<std::uint64_t>(clocksPerStep));
    const int partial = static_cast<int>(remainder % static_cast<std::uint64_t>(clocksPerStep));
    for (int index = 0; index < fullSteps; ++index)
        sum += static_cast<std::int64_t>(clocksPerStep) * scaleNum(groove, index, amount);
    if (partial != 0)
        sum += static_cast<std::int64_t>(partial) * scaleNum(groove, fullSteps, amount);
    return sum;
}

// A cycle spans length * clocksPerStep clocks. The gap at its boundary uses
// the preceding step, then the newly playing steps own the following gaps.
// The first cycle substitutes the opening sentinel for that preceding step.
// Its separate denominator absorbs the substitution without shifting later cycles.
class HostTimeline {
public:
    void configure(int length, int clocksPerStep, int groove, int amount) noexcept
    {
        clocksPerStep_ = clocksPerStep;
        period_ = static_cast<std::uint64_t>(length * clocksPerStep);
        straight_ = amount == 0;
        weights_[0] = 0;
        for (int step = 0; step < length; ++step)
        {
            weights_[static_cast<std::size_t>(step + 1)] = weights_[static_cast<std::size_t>(step)]
                + scaleNum(groove, step, amount);
        }
        loopFirst_ = scaleNum(groove, length - 1, amount);
        openingFirst_ = scaleNum(groove, 15, amount);
        loopUnits_ = clocksPerStep * weights_[static_cast<std::size_t>(length)];
        openingUnits_ = loopUnits_ + openingFirst_ - loopFirst_;
    }

    double tickPpq(std::uint64_t tick) const noexcept
    {
        if (tick > maxTick)
            return std::numeric_limits<double>::max();
        if (straight_)
            return static_cast<double>(tick) / 24.0;

        const auto remainder = tick % period_;
        const auto base = tick - remainder;
        if (remainder == 0)
            return static_cast<double>(base) / 24.0;
        const auto afterFirst = remainder - 1;
        const auto perStep = static_cast<std::uint64_t>(clocksPerStep_);
        const auto step = static_cast<std::size_t>(afterFirst / perStep);
        const auto partial = static_cast<int>(afterFirst % perStep);
        const int numerator = (base == 0 ? openingFirst_ : loopFirst_)
            + clocksPerStep_ * weights_[step] + partial * (weights_[step + 1] - weights_[step]);
        const int denominator = base == 0 ? openingUnits_ : loopUnits_;
        const double offset = static_cast<double>(period_) * numerator / denominator;
        return (static_cast<double>(base) + offset) / 24.0;
    }

    std::uint64_t tickAtOrAfter(double ppq) const noexcept
    {
        if (!(ppq > 0.0))
            return 0;
        const double straightTicks = ppq * 24.0;
        if (straightTicks >= static_cast<double>(maxTick))
            return maxTick;
        const auto base = (static_cast<std::uint64_t>(straightTicks) / period_) * period_;
        auto low = base;
        auto high = std::min(maxTick, base + period_);
        // Both cycle boundaries are on the straight grid. Check the adjacent
        // cycle only if floating-point rounding placed the estimate outside it.
        if (low >= period_ && tickPpq(low) > ppq)
            low -= period_;
        if (high < maxTick && tickPpq(high) < ppq)
            high = std::min(maxTick, high + period_);
        while (low < high)
        {
            const auto middle = low + (high - low) / 2;
            if (tickPpq(middle) < ppq)
                low = middle + 1;
            else
                high = middle;
        }
        return low;
    }

private:
    static constexpr std::uint64_t maxTick = std::uint64_t{1} << 42;
    std::array<int, 17> weights_ {};
    std::uint64_t period_ = 1;
    int clocksPerStep_ = 1;
    int loopFirst_ = 128;
    int openingFirst_ = 128;
    int loopUnits_ = 128;
    int openingUnits_ = 128;
    bool straight_ = true;
};

} // namespace swaraxt::groove
