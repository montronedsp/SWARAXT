/* Copyright 2011 Emilie Gillet, adaptations 2026 MontroneDSP.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * High-resolution FM-1 interpretation of the SWARA XT board. The original
 * code path and its 39.216 kHz DAC model stay in effects.h. This path runs
 * once per physical frame, after voice reconstruction and before Clouds. */
#pragma once
#include "fm_fixed.h"
#include "effects.h"

enum { FINE_RATE=22491, FINE_BOARD=20000, FINE_LINE=1280, FINE_PITCH=1152 };
#ifdef SWARA_F12_DLY
#include "fine_delay.h"
#endif
typedef struct {
#ifdef SWARA_F12_DLY
    FineDelay delay;
    int16_t line[DLY_WORDS]; // one active board program, mutually exclusive
#else
    int16_t line[FINE_LINE];
#endif
    unsigned clock,period,phase_step;
    int lp;
} FxFine;

static inline int fine_sat(int x){return fx_clip(x,-32768,32767);}
// Truncate magnitude for feedback so even one negative count drains.
// Input and coefficient magnitudes are at most 32768 and 256.
static inline int fine_gain(int x,int k){return fm_trunc(x*k,8);}
static inline int fine_lerp(int a,int b,int k){return a+(((b-a)*k+128)>>8);}
static inline unsigned fine_wrap(unsigned i){return i>=FINE_LINE?i-FINE_LINE:i;}
static inline int fine_curve(const uint16_t *table,int x){
    unsigned i=(unsigned)(x+32768)>>4;
    int a=table[i],b=table[i+(i!=4095)];
    return (a-2048)*16+(b-a)*(x&15);
}
// Q15 coefficients matched to the time constant of each board one-pole.
// The input and destination are Q15, with a Q15 product bounded by
// 65535 * 15077. Move one count at the end so a silent filter drains.
static const int16_t fine_poles[129]={
    0,114,228,342,456,570,684,798,912,1026,1141,1255,
    1369,1484,1598,1713,1828,1942,2057,2172,2287,2401,2516,2631,
    2746,2862,2977,3092,3207,3323,3438,3553,3669,3784,3900,4016,
    4131,4247,4363,4479,4595,4711,4827,4943,5059,5175,5292,5408,
    5525,5641,5758,5874,5991,6108,6225,6341,6458,6575,6692,6810,
    6927,7044,7161,7279,7396,7514,7631,7749,7867,7985,8103,8221,
    8339,8457,8575,8693,8811,8930,9048,9167,9285,9404,9523,9642,
    9761,9880,9999,10118,10237,10356,10476,10595,10715,10834,10954,11074,
    11194,11314,11434,11554,11674,11794,11915,12035,12156,12276,12397,12518,
    12639,12760,12881,13002,13123,13245,13366,13488,13609,13731,13853,13975,
    14097,14219,14341,14463,14586,14708,14831,14954,15077,
};
static inline int fine_follow(int x,int y,int k){
    int d=x-y;
    return y+((d*k+(d>0?32767:0))>>15);
}
// The 1280-word delay grid is intentional. A 44.1 kHz phase accumulator
// selects write instants at the original wall-clock intervals, including
// the raw sample-and-hold programs. Never round a decimation period to an
// integer number of hardware frames.
static inline int fine_due(FxFine *f){
    f->clock+=FINE_BOARD;
    if(f->clock<f->period)return 0;
    f->clock-=f->period;
    return 1;
}
static inline void fine_configure(FxFine *f,FxUnit *s){
    unsigned p=s->program;
#ifdef SWARA_F12_DLY
#ifdef SWARA_F12_MODES
    if(!s->legacy && delay_program(p)){
#else
    if(delay_program(p)){
#endif
        delay_configure(&f->delay,s);
        return;
    }
#endif
    if(p==FX_COMB_PLUS || p==FX_COMB_MINUS){
        unsigned delay=(fx_comb_delays[s->x]*FINE_RATE+10000u)/FINE_BOARD;
        s->read=fine_wrap(s->write+FINE_LINE-delay);
    }else if(p==FX_RING){
        // 16-bit phase increment with 12 fractional bits. Split the
        // scaling so neither the product nor the phase needs 64 bits.
        unsigned n=s->increment*FINE_BOARD;
        f->phase_step=(n/FINE_RATE)*4096+((n%FINE_RATE)*4096+11245)/FINE_RATE;
    }else if(p==FX_LOOP && s->y>=128){
        if(!s->recorded)return;
        s->start=fine_wrap(s->write+FINE_LINE-s->duration);
        // Original pitch ratio is Q8. Retain the fraction lost by the
        // legacy division before adjusting for the playback clock.
        unsigned ratio=fx_pitch_ratio[128-(s->x>>1)+(s->record_x>>1)];
        unsigned div=fx_delay_decimation[s->record_x]*FINE_RATE;
        // Q20. Even (31 * 22491 - 1) * 4096 + div/2 fits uint32.
        unsigned n=ratio*FINE_BOARD;
        f->phase_step=(n/div)*4096+((n%div)*4096+div/2)/div;
    }else if(p==FX_CRUSH || (p>=FX_DELAY && p<=FX_LOOP)){
        unsigned period=s->decimate*FINE_RATE;
        if(f->period!=period){
            f->period=period;
            if(f->clock>=period)f->clock=period-1;
        }
        f->lp=fine_poles[s->gain];
    }
}
static inline int fine_pitch_tap(const FxFine *f,unsigned pos,int frac){
    unsigned next=pos+1==FINE_PITCH?0:pos+1;
    return fine_lerp(f->line[pos],f->line[next],frac);
}
static inline int fine_code(FxFine *f,FxUnit *s,int n){
    int x=s->x,y=s->y;
    switch(s->program){
    case FX_DIST:{
        int a=fine_lerp(n,fine_curve(fx_fold,n),x);
        return fine_lerp(a,fine_curve(fx_distortion,a),y);
    }
    case FX_CRUSH:
        // Rate/bit reduction is the selected effect. Keep its exact grid.
        if(fine_due(f))s->held=(fx_quantize(n*256)&s->mask)*16;
        return s->held;
    case FX_COMB_PLUS:case FX_COMB_MINUS:{
        int d=f->line[s->read],feedback=fine_gain(d,y);
        f->line[s->write]=fine_sat(n+(s->program==FX_COMB_PLUS?feedback:-feedback));
        s->read=fine_wrap(s->read+1);s->write=fine_wrap(s->write+1);
        return fine_sat(n+d);
    }
    case FX_RING:{
        s->phase=(s->phase+f->phase_step)&0xfffffff;
        unsigned i=s->phase>>20;
        int a=(int)fx_sine[i]-128,b=(int)fx_sine[i+1]-128;
        int sine=a*256+(b-a)*(int)((s->phase>>12)&255);
        return fine_lerp(n,fm_trunc(n*sine,16),y);
    }
    case FX_DELAY:case FX_FB:case FX_DUB:
    case FX_16:case FX_12:case FX_8:case FX_3_16:
#ifdef SWARA_F12_MODES
        if(!s->legacy)return delay_tick(&f->delay,f->line,s,n);
        // Fall through to the complete 91430 path. Ordinary Legacy
        // delays retain both pole filters because s->raw remains false.
#elif defined(SWARA_F12_DLY)
        return delay_tick(&f->delay,f->line,s,n);
#endif
    case FX_RAW_FB:case FX_RAW_DUB:
        if(!s->raw)s->input=fine_follow(n,s->input,f->lp);
        if(fine_due(f)){
            int d=f->line[s->read];
            f->line[s->write]=fine_sat((s->raw?n:s->input)+fine_gain(d,s->feedback));
            s->held=d;
            s->read=fine_wrap(s->read+1);s->write=fine_wrap(s->write+1);
        }
        if(!s->raw)s->output=fine_follow(s->held,s->output,f->lp);
        return fine_sat(n+fine_gain(s->raw?s->held:s->output,y));
    case FX_LOOP:{
        if(y<128){
            s->input=fine_follow(n,s->input,f->lp);
            if(fine_due(f)){
                f->line[s->write]=s->input;
                s->write=fine_wrap(s->write+1);s->recorded=1;
            }
            return n;
        }
        if(!s->recorded || s->hold)return 0;
        unsigned a=s->phase>>20,b=a+1==s->duration?0:a+1;
        int v=fine_lerp(f->line[fine_wrap(s->start+a)],f->line[fine_wrap(s->start+b)],(s->phase>>12)&255);
        s->phase+=f->phase_step;
        if(s->phase>=s->duration*1048576u)s->phase-=s->duration*1048576u;
        return v;
    }
    case FX_PITCH:{
        f->line[s->write]=n;
        if(++s->write==FINE_PITCH)s->write=0;
        unsigned a=s->phase>>8,b=a+FINE_PITCH/2;
        if(b>=FINE_PITCH)b-=FINE_PITCH;
        unsigned dist=b+FINE_PITCH-s->write;
        if(dist>=FINE_PITCH)dist-=FINE_PITCH;
        if(dist>=FINE_PITCH/2)dist=FINE_PITCH-1-dist;
        int frac=s->phase&255;
        int blend=fine_lerp(fine_pitch_tap(f,a,frac),fine_pitch_tap(f,b,frac),dist*256/(FINE_PITCH/2));
        s->phase+=s->increment;
        if(s->phase>=FINE_PITCH*256)s->phase-=FINE_PITCH*256;
        return fine_lerp(n,blend,y);
    }
    default:return n;
    }
}
// Separate minimum-phase 44.1 kHz magnitude fit to the original board
// through 19.1 kHz. Q18 sections, Q20 state. Section impulse L1 norms
// <3.07 and <1.80 (cascade), trim 1.0884. No 12-bit re-quantization.
static inline int fine_dac(FxDac *d,int code){
    int *z=d->z;
    int n=code*32;
    int a=n+z[0];
    z[0]=fx_product(n,157041)-fx_product(a,-144776)+z[1];
    z[1]=fx_product(n,18555)-fx_product(a,83564);
    int b=a+z[2];
    z[2]=fx_product(a,78195)-fx_product(b,342339)+z[3];
    z[3]=fx_product(a,-15903)-fx_product(b,164805);
    return fx_product(b,285321);
}
