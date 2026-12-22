// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

#include "Engine/DspBoard/FineBoardProcessor.h"

namespace swaraxt {

// Host-rate mono effects only. The engine owns SRC and final DC protection.
class FineFxStage {
public:
    void prepare(double rate)
    {
        board_.prepare(rate);
        masterRamp_ = std::max(1, static_cast<int>(std::ceil(0.004 * rate)));
        fadeStep_ = static_cast<float>(board::sampleRate / (120.0 * rate));
        reset();
    }

    void reset() noexcept
    {
        board_.reset();
        gainRemaining_ = 0;
        level_ = levelTarget_ = 1.0f;
    }

    void activate(float gain, float target, bool fadeIn) noexcept
    {
        reset();
        setMaster(gain, true);
        setMaster(target, false);
        if (fadeIn)
            level_ = 0.0f;
    }

    void setMaster(float value, bool snap) noexcept
    {
        if (snap)
        {
            gain_ = gainTarget_ = value;
            gainRemaining_ = 0;
        }
        else if (value != gainTarget_)
        {
            gainTarget_ = value;
            gainRemaining_ = masterRamp_;
            gainDelta_ = (gainTarget_ - gain_) / static_cast<float>(masterRamp_);
        }
    }

    void startFadeOut() noexcept { levelTarget_ = 0.0f; }
    bool muted() const noexcept { return level_ == 0.0f; }
    void configure(board::BoardControl control) noexcept { board_.configure(control); }
    void panic() noexcept { board_.panic(); }

    float process(float input) noexcept
    {
        if (gainRemaining_ > 0)
        {
            gain_ += gainDelta_;
            if (--gainRemaining_ == 0)
                gain_ = gainTarget_;
        }

        level_ += std::clamp(levelTarget_ - level_, -fadeStep_, fadeStep_);
        const float wet = board_.process(std::isfinite(input) ? input : 0.0f);
        const float output = wet * level_ * gain_;
        if (std::isfinite(output))
            return output;

        // Invalidate all wet history in constant time after a numerical fault.
        board_.reset();
        return 0.0f;
    }

private:
    board::FineBoardProcessor board_;
    float gain_ = 0.85f, gainTarget_ = 0.85f, gainDelta_ = 0.0f;
    float level_ = 1.0f, levelTarget_ = 1.0f, fadeStep_ = 0.0f;
    int masterRamp_ = 1, gainRemaining_ = 0;
};

} // namespace swaraxt
