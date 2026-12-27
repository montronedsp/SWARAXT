// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Ui/AppleShowcaseSession.h"

extern "C" bool swaraxtClaimShowcase()
{
    return swaraxt::ui::detail::claimAppleShowcaseSession();
}
