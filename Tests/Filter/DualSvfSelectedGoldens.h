// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "DualSvfV03Goldens.h"
#include "RateConversionConfig.h"

#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
// The six Q20 host rows were checked against the indexed filter-delay and
// converter replay. The corresponding pre-delay v03 references are unchanged.
inline constexpr std::uint64_t dualRelativeHostGoldens[3] = {
    0x2c4fc677634ca633ull, 0x105b770a91221a0full, 0xd1236d4feac00b83ull
};
inline constexpr std::uint64_t dualIndependentHostGoldens[3] = {
    0x6856ae8801741017ull, 0x55e94781ed6e60a1ull, 0x8fa5d9efb342b104ull
};
#else
inline constexpr auto& dualRelativeHostGoldens = dualRelativeGoldens;
inline constexpr auto& dualIndependentHostGoldens = dualIndependentGoldens;
#endif
