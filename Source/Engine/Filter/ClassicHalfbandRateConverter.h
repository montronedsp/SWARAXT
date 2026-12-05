// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Engine/SampleRate/PolyphaseHalfband2x.h"

namespace swaraxt {

// Fixed native transaction. The first 2x pair protects the native band;
// additional pairs have a wider normalized transition.
class ClassicHalfbandRateConverter {
public:
    static constexpr int kLatency = 6;
    static constexpr int kInputDelay = 3;

    void prepare(int factor) noexcept
    {
        depth_ = factor <= 1 ? 0 : factor <= 2 ? 1 : factor <= 4 ? 2 : 3;
        for (std::size_t stage = 0; stage < up_.size(); ++stage)
        {
            const auto& design = stage == 0 ? kNarrowHalfband : kWideHalfband;
            up_[stage].configure(design);
            down_[stage].configure(design);
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& stage : up_) stage.reset();
        for (auto& stage : down_) stage.reset();
        padding_.fill(0.0f);
        paddingPosition_ = paddingRemaining_ = 0;
    }

    int inputDelay() const noexcept { return depth_ <= 1 ? depth_ * 2 : kInputDelay; }
    int latency() const noexcept { return depth_ == 0 ? 0 : kLatency; }

    bool atZero() const noexcept
    {
        for (int i = 0; i < depth_; ++i)
        {
            const auto stage = static_cast<std::size_t>(i);
            if (!up_[stage].atZero() || !down_[stage].atZero()) return false;
        }
        return paddingRemaining_ == 0 && padding_[0] == 0.0f && padding_[1] == 0.0f;
    }

    void advanceZero() noexcept
    {
        // The zero padding history stays unchanged. Keep its cursor aligned.
        if (depth_ == 1) paddingPosition_ = 1 - paddingPosition_;
    }

    bool tailActive() const noexcept
    {
        double residual = 0.0;
        for (int i = depth_ - 1; i >= 0; --i)
            residual = 0.5 * residual + down_[static_cast<std::size_t>(i)].decimationResidualEnergy();
        return paddingRemaining_ > 0 || residual > 1e-14;
    }

    template<bool = false, class Process>
    float process(float input, Process&& nonlinear) noexcept
    {
        switch (depth_)
        {
            case 3: return convert<0, 3>(input, nonlinear);
            case 2: return pad(convert<0, 2>(input, nonlinear), 1);
            case 1: return pad(convert<0, 1>(input, nonlinear), 2);
            default: return nonlinear(input);
        }
    }

private:
    template<int Stage, int Depth, class Process>
    float convert(double input, Process& nonlinear) noexcept
    {
        auto pair = up_[Stage].interpolate(input);
        for (double& sample : pair)
        {
            if constexpr (Stage + 1 == Depth)
                sample = nonlinear(static_cast<float>(sample));
            else
                sample = convert<Stage + 1, Depth>(sample, nonlinear);
        }
        return static_cast<float>(down_[Stage].decimate(pair));
    }

    float pad(float value, int delay) noexcept
    {
        const auto i = static_cast<std::size_t>(paddingPosition_);
        const float output = padding_[i];
        padding_[i] = value;
        if (++paddingPosition_ == delay) paddingPosition_ = 0;
        if (value > 1e-7f || value < -1e-7f) paddingRemaining_ = delay;
        else if (paddingRemaining_ > 0) --paddingRemaining_;
        return output;
    }

    std::array<PolyphaseHalfband2x, 3> up_, down_;
    std::array<float, 2> padding_ {};
    int depth_ = 0;
    int paddingPosition_ = 0, paddingRemaining_ = 0;
};

} // namespace swaraxt
