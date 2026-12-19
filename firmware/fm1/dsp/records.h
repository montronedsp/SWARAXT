/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "mod_patch.h"
typedef struct { char text[11]; } Label;
typedef struct {
    Label name;
    uint8_t shape[2],tmb[2];
    int8_t range[2];
    uint8_t detune,op,balance,sub,noise,subshape,mask,trim,cut,res;
    uint8_t amp[4],env[4];
    ModLfo lfo[2];
    Route route[12];
    uint8_t depth_env,depth_lfo;
} Sound;
