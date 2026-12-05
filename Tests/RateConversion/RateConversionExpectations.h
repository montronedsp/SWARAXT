// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RateConversionConfig.h"
#include "Engine/Filter/FilterQuality.h"
#include <cmath>

namespace swaraxt::test {
inline constexpr double kRateConversionNativeRate = 20'000'000.0 / 510.0;
#if defined(SWARAXT_RESEARCH_CLASSIC_HALFBAND)
inline constexpr int kExpectedFilterDelay = 6;
#else
inline constexpr int kExpectedFilterDelay = 256;
#endif

inline constexpr int expectedClassicControlDelay(FilterQuality quality) noexcept
{
#if defined(SWARAXT_RESEARCH_CLASSIC_HALFBAND)
    return quality == FilterQuality::eco ? 2 : 3;
#else
    static_cast<void>(quality);
    return 128;
#endif
}

inline int expectedPdc(double rate) noexcept
{
    int hostDelay = 128;
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
    if (rate >= kRateConversionNativeRate)
        hostDelay = 8;
#endif
    return static_cast<int>(std::ceil((kExpectedFilterDelay + hostDelay)
                                      * rate / kRateConversionNativeRate));
}
}
