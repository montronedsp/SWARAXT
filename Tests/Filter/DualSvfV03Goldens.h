// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

// One Analog-SVF-v03 row per stimulus on the FW-VCA baseline 5114540.
// Matched MSVC 19.44.35222 Release, JUCE 9.0.1, native rate 20000000/510.
// Linux GCC and Clang Release/Debug candidate fingerprints corroborate
// these host and pre-delay values. Historical v03 rows are in v1.4.0.

// Host: 48 kHz, 256 samples, 100 blocks, factory preset 0, note 48/110 at
// block 0 and note 60/96 at block 40. Q20 of the left channel, FNV-1a.
// Native: the same stimuli, 20960 pre-delay samples, same Q20/FNV-1a rule.
// The V2164 audio cell is applied before the C14/R12 output low-pass, so
// these fingerprints differ from the earlier low-pass-then-gain captures.
// Timing columns are Follow, Independent, Relative. Section 1 ignores
// Filter 2. FX Off and Delay Dub share the pre-FX native hash.
inline constexpr std::uint64_t dualRelativeGoldens[3] = {
    0xe9f8a662f69c3b19ull, 0x8e60c0580f1a0fbbull, 0xb1055f69aea53bb1ull
};
inline constexpr std::uint64_t dualIndependentGoldens[3] = {
    0xe5ffddcd082b6b17ull, 0x5530cac2f281f83full, 0xa392dd7174b62deaull
};
inline constexpr std::uint64_t dualRelativeNativeGoldens[3] = {
    0xad3b4b7bc9c90214ull, 0x8a52cbdbcbfcdfc4ull, 0xcbc2435c71072724ull
};
inline constexpr std::uint64_t dualIndependentNativeGoldens[3] = {
    0x4b7f368130398e33ull, 0xfbde3122084edfdcull, 0x079e344b453c024cull
};
inline constexpr std::uint64_t dualTimingNativeGoldens[3][3] = {
    { 0xeafc025e422f34eeull, 0xeafc025e422f34eeull, 0xeafc025e422f34eeull },
    { 0x1d6a80b57bb16348ull, 0x4b7f368130398e33ull, 0x9b4b0a8c5bb2804bull },
    { 0x9e43635fe600f9a6ull, 0xca93c20ce50f70fdull, 0x01f019ded0d2a204ull }
};
