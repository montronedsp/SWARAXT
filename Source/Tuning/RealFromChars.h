// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <charconv>
#include <system_error>

#if defined(__APPLE__) || defined(SWARAXT_FORCE_PORTABLE_REAL_PARSER)
#include "../../third_party/fast_float/include/fast_float/fast_float.h"
#endif

namespace swaraxt::tuning::detail {

inline std::from_chars_result realFromChars(const char* first, const char* last, double& value) noexcept
{
#if defined(__APPLE__) || defined(SWARAXT_FORCE_PORTABLE_REAL_PARSER)
    // Keep the macOS 11 target independent of newer libc++ floating-point symbols.
    // fast_float may write to its destination on range error. Publish only success.
    double parsedValue {};
    const auto parsed = fast_float::from_chars(first, last, parsedValue, fast_float::chars_format::general);
    if (parsed.ec == std::errc {})
        value = parsedValue;
    return {parsed.ptr, parsed.ec};
#else
    return std::from_chars(first, last, value, std::chars_format::general);
#endif
}

} // namespace swaraxt::tuning::detail
