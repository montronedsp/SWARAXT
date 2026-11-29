// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace avrlib {

// Decode the AVR byte pattern without an out-of-range conversion to int8_t.
constexpr std::int8_t SignedByteFromBits(std::uint8_t bits) noexcept {
  return static_cast<std::int8_t>(static_cast<int>(bits ^ 0x80) - 128);
}

// Oscillator and bipolar modulation inputs are offset binary: 0 is -128.
constexpr std::int8_t CenteredByte(std::uint8_t value) noexcept {
  return static_cast<std::int8_t>(static_cast<int>(value) - 128);
}

// MULS and MULSU both retain bits 8..15 of a representable signed product.
constexpr std::int8_t SignedHighByte(int product) noexcept {
  return SignedByteFromBits(static_cast<std::uint8_t>(static_cast<std::uint16_t>(product) >> 8));
}

// MULSU returns a signed high byte, i.e. floor(value * gain / 256).
constexpr std::int8_t S8U8MulShift8(std::int8_t value, std::uint8_t gain) noexcept {
  return SignedHighByte(value * gain);
}

}  // namespace avrlib
