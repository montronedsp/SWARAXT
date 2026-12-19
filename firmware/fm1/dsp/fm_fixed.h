/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

// PI32v2 -Os emits divisions even for constant powers of two. Bias only
// negative inputs before arithmetic shift to preserve C truncation.
// 1 <= bits <= 16. The bias cannot overflow, including at INT32_MIN.
static inline int32_t fm_trunc(int32_t x,unsigned bits){
    return (x+((x>>31)&((1<<bits)-1)))>>bits;
}
