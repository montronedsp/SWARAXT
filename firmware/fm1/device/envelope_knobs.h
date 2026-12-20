/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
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
