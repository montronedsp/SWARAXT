// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_events/juce_events.h>

#include <chrono>

namespace swaraxt::test {

template <typename Predicate>
bool dispatchUntil(Predicate ready)
{
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    auto& messages = *juce::MessageManager::getInstance();
    while (!ready() && Clock::now() < deadline)
        if (!messages.runDispatchLoopUntil(10))
            break;
    return ready();
}

} // namespace swaraxt::test
