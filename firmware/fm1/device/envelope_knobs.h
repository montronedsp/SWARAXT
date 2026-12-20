/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#ifdef SWARA_F12_LIVE
// Session-only, shared by AMP and FILTER. The HAL reports signed 16-bit
// accumulated clicks. Apply one fixed scale even on the first click.
static uint8_t envelope_speed=2;
static void envelope_controls(int select,int *delta){
    envelope_speed=(uint8_t)limit((int)envelope_speed+select,0,3);
    const int scale=1<<envelope_speed;
    for(unsigned i=0;i<4;i++)delta[i]*=scale;
}
#else
// Measure successive foreground reads of real detents. Never amplify
// the first event, a reversal, or an ambiguous multi-detent backlog.
typedef struct { uint32_t last; int direction; unsigned run; } EnvelopeTurn;
static EnvelopeTurn envelope_turns[4];
static int envelope_delta(unsigned knob,int steps,uint32_t now){
    if(!steps)return 0;
    EnvelopeTurn *t=envelope_turns+knob;
    uint32_t elapsed=now-t->last;
    int dir=steps>0?1:-1;
    int single=steps==dir;
    unsigned gain=1;
    if(single && dir==t->direction && elapsed && elapsed<=50){
        if(t->run<3)++t->run;
        if(t->run>=3)gain=elapsed<=24?7:3;
    }else t->run=single?1:0;
    t->last=now;t->direction=dir;
    return steps*(int)gain;
}
#endif
