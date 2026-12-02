// Copyright2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Original closed-VCA references from 5114540 after the FW-VCA correction.
// Matched historical, main and candidate MSVC Release captures.
// The Phase 3 authority and pre-FW-VCA values remain at v1.4.0.
#pragma once
#include "ExactParityGoldens.h"
namespace swaraxt_current_golden {
using swaraxt_golden::Entry;using swaraxt_golden::find;
inline constexpr Entry kIntegrated[] = {
    {"off_default", 0xd77d27577e76e639ull, 4096},
    {"distortion_default", 0xe44d5617720b68bcull, 4096},
    {"crush_default", 0x5a6a54842dd60000ull, 4096},
    {"combPositive_default", 0x2c9e53e1491c4cb4ull, 4096},
    {"combNegative_default", 0x5a25ce6b7b989d1eull, 4096},
    {"ringMod_default", 0x699009c2fe3a0ad8ull, 4096},
    {"delay_default", 0xc70b3e48454a5298ull, 4096},
    {"delayFeedback_default", 0xc70b3e48454a5298ull, 4096},
    {"delayDub_default", 0xc70b3e48454a5298ull, 4096},
    {"crushDelayFeedback_default", 0xc70b3e48454a5298ull, 4096},
    {"crushDelayDub_default", 0xc70b3e48454a5298ull, 4096},
    {"delay16_default", 0xc70b3e48454a5298ull, 4096},
    {"delay12_default", 0xc70b3e48454a5298ull, 4096},
    {"delay8_default", 0xc70b3e48454a5298ull, 4096},
    {"delay3_16_default", 0xc70b3e48454a5298ull, 4096},
    {"looper_default", 0xc70b3e48454a5298ull, 4096},
    {"pitch_default", 0x2fd3937724a20fdeull, 4096},
    {"distortion_cv1min", 0x9950aa720e0a5b99ull, 4096},
    {"distortion_cv1max", 0xb566c30850d063d7ull, 4096},
    {"delayFeedback_cv2max", 0xa437f51b53265d4full, 4096},
    {"looper_replay", 0x498bdf8aa0c12972ull, 2048},
    {"seq_ringmod", 0xbe7fb0911be00383ull, 4096},
};
inline constexpr int kIntegratedCount = 22;
// Host output with the unconditional 0.7 Hz blocker and the closed-VCA
// transaction. Classic FX-Off bypass values are recorded separately below.
inline constexpr Entry kClassicHostDcBlocked[] = {
    {"Test A basic saw", 0x0a62c0f6681cf664ull, 44100},
    {"Test B basic square", 0x01e448c8a5bb8a27ull, 44100},
    {"Test C two oscillators", 0x0c203d7c4e2776bbull, 44100},
    {"Test F filter low resonance", 0xab4c8eddd103dbdaull, 44100},
    {"Test G filter high resonance", 0x287e0053d00fd177ull, 44100},
    {"Test I normal envelope", 0xfd811aac35a410c4ull, 44100},
    {"Test D noise only", 0x15ec8660e268a11eull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicHostDcBlockedCount = 8;
// Classic FX-Off after the qualified host-blocker bypass. The seven sounding
// hashes differ from kClassicHostDcBlocked only by that 0.7 Hz stage.
inline constexpr Entry kClassic[] = {
    {"Test A basic saw", 0xa0170917eb8731a0ull, 44100},
    {"Test B basic square", 0xfa8e31c17123ba0full, 44100},
    {"Test C two oscillators", 0xed0e23af5b2741b8ull, 44100},
    {"Test F filter low resonance", 0xf56db4835492a675ull, 44100},
    {"Test G filter high resonance", 0x37836a7820371a62ull, 44100},
    {"Test I normal envelope", 0x0b277e77275a1d64ull, 44100},
    {"Test D noise only", 0xfb251126ccf453cbull, 44100},
    {"Test J silence", 0x81296f5b21ed7843ull, 44100},
};
inline constexpr int kClassicCount = 8;
}
