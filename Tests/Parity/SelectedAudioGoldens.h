// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "CurrentAudioGoldens.h"
#include "RateConversionConfig.h"

#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
namespace swaraxt_selected_golden {
using swaraxt_golden::Entry;
using swaraxt_golden::find;

// IR3109 pole saturation, 9112af5. Same stimuli as CurrentAudioGoldens.h
// with the approved Classic halfbands and hybrid host converter.
// The continuous-blocker entries also match the independent DC replay.
inline constexpr Entry kClassic[] = {
    {"Test A basic saw", 0x0860af9fee9ba8d1ull, 44100},
    {"Test B basic square", 0x56ba2bede59b1519ull, 44100},
    {"Test C two oscillators", 0x1d3d804a5ef70c62ull, 44100},
    {"Test F filter low resonance", 0x44b62946ef20d74cull, 44100},
    {"Test G filter high resonance", 0x059c45a74c6cf10cull, 44100},
    {"Test I normal envelope", 0x84df380fd2facbabull, 44100},
    {"Test D noise only", 0xbb60759414dee15eull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicCount = 8;

inline constexpr Entry kClassicHostDcBlocked[] = {
    {"Test A basic saw", 0x1350bb8f7da61950ull, 44100},
    {"Test B basic square", 0xc24eff052f262980ull, 44100},
    {"Test C two oscillators", 0x938bee7a097110c1ull, 44100},
    {"Test F filter low resonance", 0x5cb4bbdb3b343943ull, 44100},
    {"Test G filter high resonance", 0x0bff0b1d9a8fcf70ull, 44100},
    {"Test I normal envelope", 0x37fbdca599f5787bull, 44100},
    {"Test D noise only", 0xc243e7236ded4c71ull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicHostDcBlockedCount = 8;

inline constexpr Entry kIntegrated[] = {
    {"off_default", 0xfb90ee6174e414e1ull, 4096},
    {"distortion_default", 0xfea25ed98191743cull, 4096},
    {"crush_default", 0x27955d73e48bff94ull, 4096},
    {"combPositive_default", 0xdb754df1d5237d5cull, 4096},
    {"combNegative_default", 0xeb20fc7a1a1efb14ull, 4096},
    {"ringMod_default", 0x548d83e83274a861ull, 4096},
    {"delay_default", 0x84faed5940d65d2bull, 4096},
    {"delayFeedback_default", 0x84faed5940d65d2bull, 4096},
    {"delayDub_default", 0x84faed5940d65d2bull, 4096},
    {"crushDelayFeedback_default", 0x84faed5940d65d2bull, 4096},
    {"crushDelayDub_default", 0x84faed5940d65d2bull, 4096},
    {"delay16_default", 0x84faed5940d65d2bull, 4096},
    {"delay12_default", 0x84faed5940d65d2bull, 4096},
    {"delay8_default", 0x84faed5940d65d2bull, 4096},
    {"delay3_16_default", 0x84faed5940d65d2bull, 4096},
    {"looper_default", 0x84faed5940d65d2bull, 4096},
    {"pitch_default", 0xd123662c1a8d3573ull, 4096},
    {"distortion_cv1min", 0x26e916a21812306eull, 4096},
    {"distortion_cv1max", 0x88737ca2e4baa9c9ull, 4096},
    {"delayFeedback_cv2max", 0x757554bd2b8db6a3ull, 4096},
    {"looper_replay", 0x80d140679c9037adull, 2048},
    {"seq_ringmod", 0xbe7fb0911be00383ull, 4096},
};
inline constexpr int kIntegratedCount = 22;

}
#else
namespace swaraxt_selected_golden = swaraxt_current_golden;
#endif
