// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Engine/DspBoard/BoardEffects.h"

#include <cstddef>
#include <iostream>
#include <stdexcept>

namespace swaraxt::board {
namespace {
void require(bool ok, const char* label)
{
    if (! ok)
        throw std::runtime_error(label);
}
}

void delayWrapTests()
{
    const Effect effectsToRun[] = {
        Effect::delay, Effect::delayFeedback, Effect::delayDub,
        Effect::crushDelayFeedback, Effect::crushDelayDub,
        Effect::delay16, Effect::delay12, Effect::delay8, Effect::delay3_16
    };
    const std::uint8_t times[] = { 0, 0, 0, 0, 0, 80, 64, 40, 96 };
    const std::uint8_t amounts[] = { 200, 200, 180, 200, 180, 0, 0, 0, 0 };
    const std::uint8_t tempos[] = { 120, 120, 120, 120, 120, 120, 90, 140, 120 };
    for (std::size_t index = 0; index < sizeof(effectsToRun) / sizeof(effectsToRun[0]); ++index)
    {
        BoardEffects effects;
        effects.reset();
        effects.line_[1280] = 42;
        Block block {};
        block.fill(1600);
        std::uint16_t previous = 0;
        bool wrapped = false;
        for (int i = 0; i < 2500 && ! wrapped; ++i)
        {
            effects.process(block, effectsToRun[index], times[index], amounts[index], tempos[index]);
            if (effects.delayPtr_ < previous)
                wrapped = true;
            previous = effects.delayPtr_;
        }
        require(wrapped, "delay processing reaches the ring boundary");
        require(effects.delayPtr_ < 1280, "delay pointer stays inside the active ring");
        require(effects.line_[1280] == 42, "the guard cell is not a delay write");
        effects.process(block, effectsToRun[index], times[index], amounts[index], tempos[index]);
        require(effects.line_[1280] == 42, "the following block still leaves the guard cell unused");
        require(effects.delayPtr_ < 1280, "the following block keeps the pointer inside the ring");
    }
    BoardEffects indexZero;
    indexZero.reset();
    indexZero.delayPtr_ = 1260;
    indexZero.delayCounter_ = 2;
    indexZero.line_[0] = -77;
    indexZero.line_[1280] = 42;
    Block boundary {};
    indexZero.process(boundary, Effect::crushDelayFeedback, 0, 255, 120);
    require(indexZero.delayPtr_ == 0, "the exact end-of-ring boundary wraps to index zero");
    boundary.fill(0);
    boundary[0] = 592;
    indexZero.process(boundary, Effect::crushDelayFeedback, 0, 255, 120);
    require(indexZero.line_[0] == 37, "the following block writes its intended sample to index zero");
    for (int block = 0; block < 48; ++block)
    {
        boundary.fill(0);
        indexZero.process(boundary, Effect::crushDelayFeedback, 0, 255, 120);
    }
    require(indexZero.delayPtr_ == 980, "the delayed read reaches the stored index-zero sample");
    boundary.fill(0);
    indexZero.process(boundary, Effect::crushDelayFeedback, 0, 255, 120);
    require(boundary[0] == 589 && boundary[1] == 589 && boundary[2] == 0,
            "the delayed output reads the intended index-zero sample exactly");
    require(indexZero.line_[980] == 12, "feedback uses that same index-zero sample");
    require(indexZero.line_[1280] == 42, "the write/read cycle leaves the guard cell untouched");
    // This state was captured from the Classic feedback-delay release at
    // maximum time. Two feedback codes circulate inside one smoothing bucket.
    BoardEffects continuous;
    constexpr auto effect = Effect::delayFeedback;
    constexpr std::uint8_t cv1 = 254, cv2 = 252, tempo = 120;
    continuous.delayPtr_ = 1279;
    continuous.delayCounter_ = 31;
    continuous.delayInput_ = -18;
    continuous.delayOutput_ = -460;
    continuous.delayed_ = -432;
    for (std::size_t i = 0; i < 1280; ++i)
        continuous.line_[i] = i % 5 == 0 ? -27 : -28;
    require(continuous.hasConstantZeroInputState(effect, cv1, cv2, tempo),
            "mixed fixed codes with constant output can retire");
    auto pending = continuous;
    pending.line_[45] = -20;
    require(!pending.hasConstantZeroInputState(effect, cv1, cv2, tempo),
            "an out-of-bucket delayed code prevents retirement");
    auto retired = continuous;
    for (int n = 0; n < 1200; ++n)
    {
        Block zero {};
        continuous.process(zero, effect, cv1, cv2, tempo);
        retired.advanceConstantZeroInputState(effect, cv1, tempo);
        require(std::all_of(zero.begin(), zero.end(), [](auto sample) { return sample == -453; }),
                "mixed delay codes emit one constant output code");
        require(retired.line_ == continuous.line_ && retired.delayed_ == continuous.delayed_
                && retired.delayPtr_ == continuous.delayPtr_ && retired.delayCounter_ == continuous.delayCounter_
                && retired.delayInput_ == continuous.delayInput_ && retired.delayOutput_ == continuous.delayOutput_,
                "decimated retirement preserves exact delay history");
    }
    for (int n = 0; n < 100; ++n)
    {
        Block driven {};
        driven[7] = 599;
        auto comparison = driven;
        continuous.process(driven, effect, 128, 240, tempo);
        retired.process(comparison, effect, 128, 240, tempo);
        require(comparison == driven, "changing delay controls and retriggering preserve reference output");
    }
    std::cout << "Delay index-zero write/read: PASS\n";
    std::cout << "Delay ring invariant: PASS\n";
}
}

int main()
{
    try
    {
        swaraxt::board::delayWrapTests();
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
