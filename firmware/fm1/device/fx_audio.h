/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * One native-rate board after the VCA. Controls, tempo and sound identity
 * change together on a synthesis boundary. The foreground owns no delay RAM. */
#pragma once
#include "effects.h"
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
static void fx_restart(const ModPatch *m,int panic){
    unsigned p=fx_choice(m->fx);
    if(panic && fx.recall==m->recall && p==fx.unit.program)fx_stop(&fx.unit);
    else fx_reset(&fx.unit,p);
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
        fx.recall=m->recall;fx.dac=(FxDac){{0}};fx.dc=0;
        fx.reset_pending=0;fx.step=1;
    }
    // A recall clears transient audio even if it selects the same effect.
    if(!p && !fx.unit.program)fx.recall=m->recall;
    if(fx.unit.program!=p || fx.recall!=m->recall){
        // Finish the old program with its own controls. A second edit
        // during fade-in reverses smoothly from the current level.
        fx.step=-1;
    }else if(p){
        fx_configure(&fx.unit,v->fx1,v->fx2,m->fx_tempo);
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
    if(fx.unit.program){
        int code=fx_code(&fx.unit,fx_quantize(q23));
        // Preserve the FM-1's headroom: 1.0 maps to 8192 PCM counts.
        n=rails(fx_dac(&fx.dac,code)/128,20480);
        if(!fx.armed)n=0;
    }
    if(fx.step){
        fx.gain+=fx.step;
        if(!fx.gain){fx.reset_pending=1;fx.step=0;}
        else if(fx.gain==FX_RAMP)fx.step=0;
        n=n*fx.gain/FX_RAMP;
    }
    return n;
}
static inline int fx_output(int n){
    if(!fx.unit.program)return n;
    // After 44.1 kHz interpolation: x - mean. 1 - exp(-2pi*0.7/44100)
    // rounded to Q24. Split the Q14 product to avoid wide helpers.
    // Fade out the old bias estimate with the signal. Dropping an
    // unscaled offset at the program boundary would produce a click.
    if(fx.step<0 || fx.reset_pending)return rails(n-(fx.dc/16384)*fx.gain/FX_RAMP,20480);
    int v=n*16384-fx.dc;
    int a=(v>>12)*1673+(((v&4095)*1673)>>12);
    fx.dc+=(a+2048)>>12;
    return rails(v/16384,20480);
}
