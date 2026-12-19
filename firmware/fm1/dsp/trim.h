/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * SWARA post-mixer gain, 0 to -18 dB in tenths. Q17 amplitude, nearest
 * grid point along the 157-sample ramp, exact endpoint and unity bypass. */
#pragma once
#ifdef SWARA_F09
#include "fm_fixed.h"
#endif
#include <stdint.h>
#include "trim_table.h"
typedef struct { int32_t from,now,to; unsigned left; } Trim;
#define UNITY_TRIM {131072,131072,131072,0}

static int32_t trim_sample(Trim *g,uint8_t attenuation,int32_t raw){
    int32_t target=sw_trim_q17[attenuation];
    if(target!=g->to){
        g->from=g->now;
        g->to=target;
        g->left=157;
    }
    if(g->left){
        --g->left;
        g->now=(g->from*(int32_t)g->left+g->to*(157-(int32_t)g->left)+78)/157;
    }
    /* |raw| <= 128. Shifted scale gains six fractional PCM bits. */
#ifdef SWARA_F09
    return fm_trunc(raw*g->now,11);
#else
    return raw*g->now/2048;
#endif
}
