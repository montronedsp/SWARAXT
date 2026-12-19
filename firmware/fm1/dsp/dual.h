/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * The foreground edits these bytes in RAM. The interrupt reads one snapshot.
 * SwControls holds pitch, oscillator 1 timbre and range, and the original ADSR. */
#pragma once
#include "swara.h"
#include "trim.h"
#ifdef SWARA_F04
#include "mod_patch.h"
#endif
typedef struct {
    uint8_t shape[2], second;
    int8_t range2;
    uint8_t detune, op, balance, sub, noise, subshape, mask, bass, trim;
#ifdef SWARA_F04
    ModPatch motion;
#endif
} DualPatch;
/* SWARA oscillator 2 defaults, faded out for the F01-D dry starting sound. */
#ifdef SWARA_F04
#define DUAL_INIT {{1,1},16,-12,12,0,0,0,0,0,15,0,0,MOD_INIT}
#else
#define DUAL_INIT {{1,1},16,-12,12,0,0,0,0,0,15,0,0}
#endif
#ifdef __cplusplus
extern "C" {
#endif
void dual_reset(void);
#ifdef SWARA_F05
uint8_t dual_random_byte(void);
#endif
#ifdef SWARA_F04
void dual_render(SwVoice *v,const SwControls *c,const DualPatch *p,int bend,int trigger,uint8_t out[40]);
#else
void dual_render(const SwControls *c,const DualPatch *p,int bend,int trigger,int audible,uint8_t out[40]);
#endif
#ifdef FM02_TRACE
const uint8_t *dual_lane(int i);
const uint8_t *dual_wrap(void);
uint32_t dual_phase(int i);
#endif
#ifdef __cplusplus
}
#endif

static void dual_block(SwVoice *v,const SwControls *c,const DualPatch *p,int bend,uint8_t block[40]){
    int strike=c->gate && (!v->gate || c->strike!=v->strike);
#ifdef SWARA_F04
    dual_render(v,c,p,bend,strike,block);
#else
    sw_envelope(v,c);
    dual_render(c,p,bend,strike,v->vca!=0,block);
#endif
    v->remaining=40;
}
typedef struct { Trim gain; uint8_t block[40]; } DualAudio;
#define DUAL_AUDIO_INIT {UNITY_TRIM,{0}}
static int32_t dual_frame(SwVoice *v,const SwControls *c,const DualPatch *p,int bend,DualAudio *audio){
    v->clock+=20000;
    if(v->clock>=22491) {
        v->clock-=22491;
        if(!v->remaining)dual_block(v,c,p,bend,audio->block);
        int32_t x=(int32_t)audio->block[40-v->remaining]-128;
        --v->remaining;
        v->prev=v->now;
        v->now=sw_gain(v,trim_sample(&audio->gain,p->trim,x));
    }
    return sw_interpolate(v);
}
