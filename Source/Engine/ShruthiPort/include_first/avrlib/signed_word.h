// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace avrlib {

// Decode the low AVR word after modular phase or pitch arithmetic.
constexpr std::int16_t SignedWordFromBits(std::uint16_t bits) noexcept {
  return static_cast<std::int16_t>(static_cast<std::int32_t>(bits ^ 0x8000u) - 32768);
}

}  // namespace avrlib
