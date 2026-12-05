// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace swaraxt {

struct HalfbandDesign {
    std::array<double, 6> even, odd;
    int evenCount, oddCount;
};

// Generated from an odd elliptic prototype with power-complementary ripple.
// The bilinear transform pairs imaginary poles into first-order allpasses.
// See Tests/RateConversion/design_halfbands.py for the independent derivation.
inline constexpr HalfbandDesign kNarrowHalfband {
    { 0.03838923499147372, 0.28520720744250505, 0.5767524101966445,
      0.7850236994347652, 0.9075251654575649, 0.9834775799172938 },
    { 0.14245393435887824, 0.43716123078756763, 0.6933565964025536,
      0.8547481059988458, 0.9487196787763401 },
    6, 5
};

inline constexpr HalfbandDesign kWideHalfband {
    { 0.049661089023694746, 0.42723440561275866 },
    { 0.19391865919014717, 0.7673793154137745 },
    2, 2
};

class PolyphaseHalfband2x {
public:
    using Pair = std::array<double, 2>;

    void configure(const HalfbandDesign& design) noexcept
    {
        design_ = &design;
        reset();
    }

    void reset(double level = 0.0) noexcept
    {
        for (std::size_t i = 0; i < even_.size(); ++i)
        {
            even_[i] = (1.0 - design_->even[i]) * level;
            odd_[i] = (1.0 - design_->odd[i]) * level;
        }
        previousOdd_ = level;
    }

    Pair interpolate(double input) noexcept
    {
        return { apply(input, even_, design_->even, design_->evenCount),
                 apply(input, odd_, design_->odd, design_->oddCount) };
    }

    double decimate(Pair input) noexcept
    {
        const double output = 0.5 * (apply(input[0], even_, design_->even, design_->evenCount) + previousOdd_);
        previousOdd_ = apply(input[1], odd_, design_->odd, design_->oddCount);
        return output;
    }

    bool atZero() const noexcept
    {
        return previousOdd_ == 0.0
            && std::all_of(even_.begin(), even_.end(), [](double value) { return value == 0.0; })
            && std::all_of(odd_.begin(), odd_.end(), [](double value) { return value == 0.0; });
    }

    double residualEnergy(double level = 0.0) const noexcept
    {
        return energy(even_, design_->even, design_->evenCount, level)
            + energy(odd_, design_->odd, design_->oddCount, level);
    }

    double decimationResidualEnergy() const noexcept
    {
        return 0.5 * (residualEnergy() + previousOdd_ * previousOdd_);
    }

private:
    using Branch = std::array<double, 6>;

    static double apply(double input, Branch& state, const Branch& coefficients, int count) noexcept
    {
        for (int section = 0; section < count; ++section)
        {
            const auto i = static_cast<std::size_t>(section);
            const double a = coefficients[i];
            const double output = a * input + state[i];
            state[i] = input - a * output;
            input = output;
        }
        return input;
    }

    // In the normalized lattice the state is s/sqrt(1-a*a). Its squared
    // deviation from equilibrium bounds the entire future output energy
    // with constant input. The conservation law composes through a cascade.
    static double energy(const Branch& state, const Branch& coefficients, int count, double level) noexcept
    {
        double sum = 0.0;
        for (int section = 0; section < count; ++section)
        {
            const auto i = static_cast<std::size_t>(section);
            const double a = coefficients[i];
            const double difference = state[i] - (1.0 - a) * level;
            sum += difference * difference / (1.0 - a * a);
        }
        return sum;
    }

    const HalfbandDesign* design_ = &kNarrowHalfband;
    Branch even_ {}, odd_ {};
    double previousOdd_ = 0.0;
};

} // namespace swaraxt
