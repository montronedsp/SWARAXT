/* SPDX-License-Identifier: GPL-3.0-or-later
 * Adapted from SWARA XT's avrlib_hd/{voice,oscillator,envelope}.h and Shruthi.
 * Copyright 2009-2014 Emilie Gillet, modifications 2026 MontroneDSP.
 * Single saw, default VCA matrix. No floating point, allocation or platform calls.
 */
#pragma once
#include <stdint.h>
#include "swara_tables.h"
#ifdef SWARA_F09
#include "fm_fixed.h"
#endif

enum { SW_ATTACK, SW_DECAY, SW_SUSTAIN, SW_RELEASE, SW_DEAD };
typedef struct {
    uint32_t strike;
    uint8_t note, velocity, gate, timbre, attack, decay, sustain, release;
    int8_t range;
} SwControls;
#define SW_DEFAULTS {0,60,100,0,0,0,40,90,30,0}

typedef struct {
    uint32_t phase, step, strike;
    uint16_t position, speed, value;
    uint8_t stage, start, target, gate, vca, zone, balance, timbre, remaining;
    uint32_t clock;
    int32_t dc, prev, now;
#ifdef SWARA_F04
    uint8_t mod_cut,mod_res;
#ifdef SWARA_F08
    uint8_t fx1,fx2;
#endif
#endif
} SwVoice;
#ifdef SWARA_F08
#define SW_INIT {0,0,0,0,0,0,SW_DEAD,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
#elif defined(SWARA_F04)
#define SW_INIT {0,0,0,0,0,0,SW_DEAD,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
#else
#define SW_INIT {0,0,0,0,0,0,SW_DEAD,0,0,0,0,0,0,0,0,0,0,0,0}

#endif
static uint32_t sw_mix(uint32_t a, uint32_t b, uint32_t f) {
    return (a*(255u-f)+b*f)>>8;
}
static uint32_t sw_read(const uint8_t *table, uint32_t phase) {
    uint32_t i=phase>>8;
    return sw_mix(table[i],table[i+1],phase&255u);
}

/* Pitch units are 1/128 semitone. Lift by whole octaves into the 97-word
 * table. Keep the 24-bit truncation before left-aligning the phase in Q32. */
static uint32_t sw_pitch24(int32_t pitch) {
    uint32_t oct=pitch<14848 ? (uint32_t)(14848-pitch+1535)/1536u : 0;
    uint32_t ref=(uint32_t)(pitch+(int32_t)oct*1536-14848);
    const uint16_t *p=lut_res_oscillator_increments+(ref>>4);
    uint32_t word=p[0]+(((uint32_t)(p[1]-p[0])*(ref&15u))>>4);
    return (word<<8)>>oct;
}
static uint32_t sw_step(uint32_t pitch) {
    return sw_pitch24((int32_t)pitch)<<8;
}

static void sw_trigger(SwVoice *v, const SwControls *c, uint8_t stage) {
    if(stage==SW_DEAD) v->value=0;
    v->start=(uint8_t)(v->value>>8);
    v->target=stage==SW_ATTACK?255:stage<=SW_SUSTAIN?2*c->sustain:0;
    v->stage=stage;
    v->position=0;
    v->speed=(stage==SW_DEAD || stage==SW_SUSTAIN)?0:
        lut_res_env_portamento_increments[stage==SW_ATTACK?c->attack:stage==SW_DECAY?c->decay:c->release];
}

static void sw_envelope(SwVoice *v,const SwControls *c) {
    if(c->gate && (!v->gate || c->strike!=v->strike)) sw_trigger(v,c,SW_ATTACK);
    if(!c->gate && v->gate) sw_trigger(v,c,SW_RELEASE);
    v->strike=c->strike;
    v->gate=c->gate;
    v->position=(uint16_t)(v->position+v->speed);
    if(v->position<v->speed) {
        v->value=(uint16_t)(v->target*255u);
        sw_trigger(v,c,(uint8_t)(v->stage+1));
    }
    if(v->speed) {
        uint32_t f=sw_read(wav_res_env_expo,v->position);
        v->value=(uint16_t)(v->start*(255u-f)+v->target*f);
    }
    uint32_t env=v->stage==SW_SUSTAIN?2u*c->sustain:v->value>>8;
    uint32_t vel=sw_mix(255,2u*c->velocity,64);
    v->vca=(uint8_t)(((255u*env>>8)*vel)>>8);

}
static void sw_control(SwVoice *v,const SwControls *c,int32_t bend) {
    sw_envelope(v,c);
    int32_t p=((int32_t)c->note+c->range)*128+bend;
    /* MIDI endpoint clamp on negative transposition, SWARA upper octave fold.
       +/-24 semitones and the kit's +/-2.5 bend keep this bounded. */
    if(p<0) p=0;
    if(p>=16384) p=14848+(p-14848)%1536;
    v->step=sw_step((uint32_t)p);
    uint32_t n=p<1536?0u:(uint32_t)(p>>7)-12u;
    v->zone=n>=96?6:(uint8_t)(n>>4);
    v->balance=(uint8_t)((n&15u)<<4);
    v->timbre=c->timbre;
    v->remaining=40;
}

static int32_t sw_raw(SwVoice *v) {
    static const uint8_t *const wave[]={
        wav_res_bandlimited_saw_0,wav_res_bandlimited_saw_1,wav_res_bandlimited_saw_2,
        wav_res_bandlimited_saw_3,wav_res_bandlimited_saw_4,wav_res_bandlimited_saw_5,
        wav_res_sine,wav_res_sine};
    v->phase+=v->step; /* free running, including gated silence */
    --v->remaining;
    if(!v->vca) return 0;
    uint32_t ph=v->phase>>16;
    uint32_t x=sw_mix(sw_read(wave[v->zone],ph),sw_read(wave[v->zone+1],ph),v->balance);
    if(x<v->timbre) x+=v->timbre>>1;
    /* The three nominally dry mixer stages each multiply by 255/256,
       truncating a nonzero byte by one. */
    return (int32_t)(x>3?x-3:0)-128;
}

/* Adapter only. Remove the waveshaper's variable DC before applying gain.
 * mean tracks x at 1/1024, bounded by 8192*1024. |out| <= 16384. */
static int32_t sw_gain(SwVoice *v,int32_t x) {
#ifdef SWARA_F09
    int32_t high=x-fm_trunc(v->dc,10);
    v->dc+=high;
    return fm_trunc(high*v->vca,8);
#else
    int32_t high=x-v->dc/1024;
    v->dc+=high;
    return (high*v->vca)/256;
#endif
}

static int32_t sw_native(SwVoice *v,const SwControls *c,int32_t bend) {
    if(!v->remaining) sw_control(v,c,bend);
    return sw_gain(v,sw_raw(v)*64);
}
static int32_t sw_interpolate(const SwVoice *v) {
#ifdef SWARA_F09
    // ceil(2^45 / 22491). With clock < 22491, excess < 22491/2^30
    // < 1/22491, so the floor is exact on every possible phase.
    uint32_t frac=(uint32_t)(((uint64_t)v->clock*1564375621u)>>30);
    return v->prev+fm_trunc((v->now-v->prev)*(int32_t)frac,15);
#else
    uint32_t frac=(v->clock<<15)/22491u;
    return v->prev+((v->now-v->prev)*(int32_t)frac)/32768;
#endif
}

/* Exact (20 MHz / 510) : 44100 ratio, causal linear interpolation with
 * one native sample of history. |delta * Q15| <= 40960 * 32767. */
static int32_t sw_frame(SwVoice *v,const SwControls *c,int32_t bend) {
    v->clock+=20000;
    if(v->clock>=22491) {
        v->clock-=22491;
        v->prev=v->now;
        v->now=sw_native(v,c,bend);
    }
    return sw_interpolate(v);
}
