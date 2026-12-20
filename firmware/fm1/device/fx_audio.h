/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * One board after the VCA. Controls, tempo and sound identity
 * change together on a synthesis boundary. The foreground owns no delay RAM. */
#pragma once
#include "effects.h"
#ifdef SWARA_F09
#include "effects_fine.h"
#ifndef SWARA_F12_LIVE
// Live quality, outside the sound bank. Publish with the same snapshot
// as all board parameters. Only the ISR may touch fine_bus and fine_live.
static uint8_t fine_select,fine_slots[2],fine_request,fine_live;
#endif
#ifdef SWARA_F12_MODES
// One session preference, no storage or patch format change. Publish the
// request in the same slot as the program. Never switch a live read head.
static uint8_t delay_legacy,delay_slots[2],delay_request;
#endif
static FxFine fine_bus
#if defined(SWARA_F12_DLY) && !defined(DINGHY_HOST)
    __attribute__((section(".pool.fine"),aligned(8)))
#endif
    ;
#ifdef SWARA_F12_MODES
// Keep the two reset paths in one auditable function shared by panic and switch.
__attribute__((noinline))
#endif
static void fine_begin(unsigned p){
#ifdef SWARA_F12_DLY
    if(p){
        // Never clear the long ring in real time. An age of zero makes
        // every old sample invalid until overwritten. Other effects only
        // address the original 1280 words, cleared as on 91430.
        memset(&fine_bus.delay,0,sizeof fine_bus.delay);
        fine_bus.clock=fine_bus.period=fine_bus.phase_step=0;
        fine_bus.lp=0;
#ifdef SWARA_F12_MODES
        if(delay_request || !delay_program(p))
#else
        if(!delay_program(p))
#endif
            memset(fine_bus.line,0,FINE_LINE*sizeof(int16_t));
    }
#elif defined(SWARA_F12_LIVE)
    if(p)memset(&fine_bus,0,sizeof fine_bus);
#else
    fine_live=p && fine_request;
    if(fine_live)memset(&fine_bus,0,sizeof fine_bus);
#endif
}
#endif
enum { FX_RAMP=120 };
typedef struct {
    FxUnit unit;
    FxDac dac;
    uint32_t recall;
    int gain,step,dc;
    uint8_t armed,reset_pending;
} FxAudio;
static FxAudio fx={.gain=FX_RAMP};
enum { LOOP_NONE, LOOP_WRITING, LOOP_EMPTY, LOOP_HELD, LOOP_PLAYING };
static volatile uint32_t loop_status;
static volatile uint32_t fx_busy;
static inline unsigned fx_choice(FxPatch p){return p.on?p.program:FX_OFF;}
#ifdef SWARA_F12_MODES
static inline void fine_start(unsigned p){
    fx.unit.legacy=p && delay_request;
    fine_begin(p);
}
#elif defined(SWARA_F09)
// Keep historical builds on their original call graph and binary layout.
#define fine_start fine_begin
#endif
static void fx_restart(const ModPatch *m,int panic){
    unsigned p=fx_choice(m->fx);
    int hold=panic && fx.recall==m->recall && p==fx.unit.program;
#if defined(SWARA_F09) && !defined(SWARA_F12_LIVE)
    if(fine_live!=fine_request)hold=0;
#endif
    if(hold)fx_stop(&fx.unit);
    else fx_reset(&fx.unit,p);
#ifdef SWARA_F09
    if(!fx.unit.hold)fine_start(p);
    else fine_bus.clock=0;
#endif
    fx.recall=m->recall;fx.dac=(FxDac){{0}};
    // A held recording can resume on a replay-CV change without a new note.
    fx.armed=fx.armed && fx.unit.hold;
    fx.gain=FX_RAMP;fx.step=fx.dc=fx.reset_pending=0;
    loop_status=LOOP_NONE;fx_busy=0;
}
static void fx_boundary(const ModPatch *m,const SwVoice *v){
    unsigned p=fx_choice(m->fx);
    if(fx.reset_pending){
        fx_reset(&fx.unit,p);
#ifdef SWARA_F09
        fine_start(p);
#endif
        fx.recall=m->recall;fx.dac=(FxDac){{0}};fx.dc=0;
        fx.reset_pending=0;fx.step=1;
    }
    // A recall clears transient audio even if it selects the same effect.
    if(!p && !fx.unit.program)fx.recall=m->recall;
    int change=fx.unit.program!=p || fx.recall!=m->recall;
#if defined(SWARA_F09) && !defined(SWARA_F12_LIVE)
    if(p && fine_request!=fine_live)change=1;
#endif
#ifdef SWARA_F12_MODES
    if(p && fx.unit.legacy!=delay_request)change=1;
#endif
    if(change){
        // Finish the old program with its own controls. A second edit
        // during fade-in reverses smoothly from the current level.
        fx.step=-1;
    }else if(p){
        fx_configure(&fx.unit,v->fx1,v->fx2,m->fx_tempo);
#ifdef SWARA_F12_LIVE
        fine_configure(&fine_bus,&fx.unit);
#elif defined(SWARA_F09)
        if(fine_live)fine_configure(&fine_bus,&fx.unit);
#endif
    }
    if(v->gate)fx.armed=1;
    const FxUnit *u=&fx.unit;
    loop_status=u->program!=FX_LOOP?LOOP_NONE:u->y<128?LOOP_WRITING:
        !u->recorded?LOOP_EMPTY:u->hold?LOOP_HELD:LOOP_PLAYING;
    // Keep flash writes out of gaps between repeats. Panic or a fully
    // bypassed slot is an explicit safe end to a sounding FX lifetime.
    fx_busy=fx.step || (p && fx.armed && !u->hold);
}
static inline int fx_native(int q23,int bypass){
    int n=bypass;
#ifdef SWARA_F12_LIVE
    // Only the gain handoff runs on this clock. Process the board once
    // per output frame, after interpolation, with no board-wide requantizer.
    (void)q23;
    const int fine=fx.unit.program!=FX_OFF;
#else
#ifdef SWARA_F09
    // Fine audio follows voice interpolation. Keep the 120-tick changeover
    // on the control clock, applying the gain only once at hardware rate.
    const int fine=fine_live;
#else
    const int fine=0;
#endif
    if(!fine && fx.unit.program){
        int code=fx_code(&fx.unit,fx_quantize(q23));
        // Preserve the FM-1's headroom: 1.0 maps to 8192 PCM counts.
#ifdef SWARA_F09
        n=rails(fm_trunc(fx_dac(&fx.dac,code),7),20480);
#else
        n=rails(fx_dac(&fx.dac,code)/128,20480);
#endif
        if(!fx.armed)n=0;
    }
#endif
    if(fx.step){
        fx.gain+=fx.step;
        if(!fx.gain){fx.reset_pending=1;fx.step=0;}
        else if(fx.gain==FX_RAMP)fx.step=0;
        // Zero the interpolation history at the handoff. Otherwise the
        // next Orig/Off frame can leak the last unscaled Fine input.
        if(!fine || !fx.gain)n=n*fx.gain/FX_RAMP;
    }
    return n;
}
#ifdef SWARA_F09
static __attribute__((noinline)) int fine_output(int n){
    int code=fine_code(&fine_bus,&fx.unit,fine_sat(n*4));
    int y=rails(fm_trunc(fine_dac(&fx.dac,code),7),20480);
    if(!fx.armed)return 0;
    return fx.gain==FX_RAMP?y:y*fx.gain/FX_RAMP;
}
#endif
static inline int fx_output(int n){
    if(!fx.unit.program)return n;
#ifdef SWARA_F12_LIVE
    n=fine_output(n);
#elif defined(SWARA_F09)
    if(fine_live)n=fine_output(n);
#endif
    // After 44.1 kHz interpolation: x - mean. 1 - exp(-2pi*0.7/44100)
    // rounded to Q24. Multiply the Q14 residual and round once.
    // Fade out the old bias estimate with the signal. Dropping an
    // unscaled offset at the program boundary would produce a click.
#ifdef SWARA_F09
    if(fx.step<0 || fx.reset_pending)return rails(n-fm_trunc(fx.dc,14)*fx.gain/FX_RAMP,20480);
    int v=n*16384-fx.dc;
    fx.dc+=(int)(((int64_t)v*1673+(1<<23))>>24);
    return rails(fm_trunc(v,14),20480);
#else
    if(fx.step<0 || fx.reset_pending)return rails(n-(fx.dc/16384)*fx.gain/FX_RAMP,20480);
    int v=n*16384-fx.dc;
    int a=(v>>12)*1673+(((v&4095)*1673)>>12);
    fx.dc+=(a+2048)>>12;
    return rails(v/16384,20480);
#endif
}
