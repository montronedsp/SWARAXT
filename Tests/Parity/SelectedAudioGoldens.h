// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "CurrentAudioGoldens.h"
#include "RateConversionConfig.h"

#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
namespace swaraxt_selected_golden {
using swaraxt_golden::Entry;
using swaraxt_golden::find;

// Windows MSVC Release, JUCE 9.0.1. Same stimuli as CurrentAudioGoldens.h
// with the approved Classic halfbands and hybrid host converter.
// The continuous-blocker entries also match the independent DC replay.
inline constexpr Entry kClassic[] = {
    {"Test A basic saw", 0x098324fc0531b9f2ull, 44100},
    {"Test B basic square", 0xe6eae6b7f66096e1ull, 44100},
    {"Test C two oscillators", 0x5d799146476175e9ull, 44100},
    {"Test F filter low resonance", 0xfbfafb939630398cull, 44100},
    {"Test G filter high resonance", 0xe2deb3e0b8c44d33ull, 44100},
    {"Test I normal envelope", 0xb9eb9e3602eee8b7ull, 44100},
    {"Test D noise only", 0xbc608dcf33fd1753ull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicCount = 8;

inline constexpr Entry kClassicHostDcBlocked[] = {
    {"Test A basic saw", 0xca1292aedb7c08afull, 44100},
    {"Test B basic square", 0x3ea96ef322979e57ull, 44100},
    {"Test C two oscillators", 0x1157a51d11597fadull, 44100},
    {"Test F filter low resonance", 0xfb0b17924723905cull, 44100},
    {"Test G filter high resonance", 0x20d6c981df0501d7ull, 44100},
    {"Test I normal envelope", 0xd124501c2c70382eull, 44100},
    {"Test D noise only", 0x1a2923d00bf79f96ull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicHostDcBlockedCount = 8;

inline constexpr Entry kIntegrated[] = {
    {"off_default", 0xe358c6d18d012ef6ull, 4096},
    {"distortion_default", 0x8f21745a1ad3445bull, 4096},
    {"crush_default", 0x27955d73e48bff94ull, 4096},
    {"combPositive_default", 0x8fe6d4837a626440ull, 4096},
    {"combNegative_default", 0x0f84743650e23e43ull, 4096},
    {"ringMod_default", 0x40ad7cc05d1ddf9bull, 4096},
    {"delay_default", 0x5faf008a59b5da9aull, 4096},
    {"delayFeedback_default", 0x5faf008a59b5da9aull, 4096},
    {"delayDub_default", 0x5faf008a59b5da9aull, 4096},
    {"crushDelayFeedback_default", 0x5faf008a59b5da9aull, 4096},
    {"crushDelayDub_default", 0x5faf008a59b5da9aull, 4096},
    {"delay16_default", 0x5faf008a59b5da9aull, 4096},
    {"delay12_default", 0x5faf008a59b5da9aull, 4096},
    {"delay8_default", 0x5faf008a59b5da9aull, 4096},
    {"delay3_16_default", 0x5faf008a59b5da9aull, 4096},
    {"looper_default", 0x5faf008a59b5da9aull, 4096},
    {"pitch_default", 0xf84bc14476e7095dull, 4096},
    {"distortion_cv1min", 0xf515ec830eee73e6ull, 4096},
    {"distortion_cv1max", 0xfeb32753cea0c04bull, 4096},
    {"delayFeedback_cv2max", 0xf5259574e4f46877ull, 4096},
    {"looper_replay", 0x669c4b2ddcd6c063ull, 2048},
    {"seq_ringmod", 0xbe7fb0911be00383ull, 4096},
};
inline constexpr int kIntegratedCount = 22;

}
#else
namespace swaraxt_selected_golden = swaraxt_current_golden;
#endif
