/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * The single-path build has no quality switch. Observe the actual control
 * and active programs, including the interval between a turn and a handoff. */
#pragma once
#ifdef SWARA_F12_LIVE
#define TEST_FINE_SELECTED (pair.motion.fx.on!=0)
#define TEST_FINE_ACTIVE (fx.unit.program!=FX_OFF)
#define TEST_BOARD_MODE(fine) assert((fine) || !pair.motion.fx.on)
#else
#define TEST_FINE_SELECTED fine_select
#define TEST_FINE_ACTIVE fine_live
#define TEST_BOARD_MODE(fine) (fine_select=(fine))
#endif
