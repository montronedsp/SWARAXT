// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <objc/runtime.h>

namespace swaraxt::ui::detail {

inline bool claimAppleShowcaseSession() noexcept
{
    // libobjc owns this inert class for the life of the process. It contains no
    // methods or plug-in pointers and survives either wrapper being unloaded.
    // Editor attachment runs on the message thread, as on Windows.
    constexpr auto marker = "MontroneDSP_SWARAXT_Free_StartupShowcaseClaimed";
    if (objc_lookUpClass(marker) != nullptr)
        return false;
    const auto parent = objc_lookUpClass("NSObject");
    if (parent == nullptr)
        return false;
    const auto allocated = objc_allocateClassPair(parent, marker, 0);
    if (allocated == nullptr)
        return false;
    objc_registerClassPair(allocated);
    return true;
}

} // namespace swaraxt::ui::detail
