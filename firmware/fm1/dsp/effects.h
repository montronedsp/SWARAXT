/* Copyright 2011 Emilie Gillet, desktop and FM-1 adaptations 2026 MontroneDSP.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Streaming form of SWARA XT DspBoard/BoardEffects.cpp (Shruthi 56bfe78).
 * Call fx_configure at each 40-frame boundary, then fx_code once per native
 * frame. No lookahead, no extra buffer latency. Board ROM is hash pinned. */
#pragma once
#include <stdint.h>
#include "fx_rom.h"
#if (-1 >> 1) != -1
#error FX requires arithmetic right shift
#endif

enum { FX_OFF, FX_DIST, FX_CRUSH, FX_COMB_PLUS, FX_COMB_MINUS, FX_RING,
       FX_DELAY, FX_FB, FX_DUB, FX_RAW_FB, FX_RAW_DUB, FX_16, FX_12, FX_8,
       FX_3_16, FX_LOOP, FX_PITCH };
typedef struct {
#ifndef SWARA_F12_LIVE
    int8_t line[1281]; // Signed comb/delay or offset-binary pitch/loop with guard.
#endif
    uint32_t phase;
    unsigned read,write,start,duration,increment;
    int input,output,held,mask;
    uint16_t ring;
    uint8_t program,x,y,decimate,gain,feedback,counter,raw;
    uint8_t recorded,record_x,hold,latched,hold_y;
#ifdef SWARA_F12_MODES
    uint8_t legacy; // Audio-owned, latched only at a silent changeover.
#endif
} FxUnit;
static inline int fx_clip(int n,int lo,int hi){return n<lo?lo:n>hi?hi:n;}
static inline int fx_mul(int n,int k){return n*k>>8;}
static inline int fx_blend(int a,int b,int k){return fx_mul(a,255-k)+fx_mul(b,k);}
static inline int fx_mix(int a,int b,int k){return a*(255-k)+b*k;}
static inline int fx_signed(unsigned n){return (int)(n&255u)-((n&128u)?256:0);}
static inline int fx_quantize(int q23){
    // BoardProcessor::processClassicFx rounds ties away from zero.
    int n=(q23+2048-(q23<0))>>12;
    return fx_clip(n,-2048,2047);
}
static void fx_reset(FxUnit *s,unsigned program){
    memset(s,0,sizeof *s);
    s->program=program;
#ifndef SWARA_F12_LIVE
    if(program==FX_LOOP || program==FX_PITCH)memset(s->line,128,sizeof s->line);
#endif
}
static void fx_stop(FxUnit *s){
    if(s->program!=FX_LOOP || !s->recorded){fx_reset(s,s->program);return;}
    s->counter=0;s->input=0;
    s->hold=1;s->latched=0;
}
static void fx_configure(FxUnit *s,unsigned x,unsigned y,unsigned bpm){
    s->x=x;s->y=y;
    unsigned p=s->program;
    if(p==FX_CRUSH){
        s->decimate=(x>>3)+1;
        s->mask=-(1<<(y*12>>8));
    }else if(p==FX_COMB_PLUS || p==FX_COMB_MINUS){
        s->read=(s->write-fx_comb_delays[x])&1023u;
    }else if(p==FX_RING){
        s->increment=fx_phase_increment[x];
    }else if(p>=FX_DELAY && p<=FX_3_16){
        unsigned duration;
        s->raw=p==FX_RAW_FB || p==FX_RAW_DUB;
        if(p<=FX_RAW_DUB){
            s->feedback=p==FX_DELAY?0:p==FX_FB || p==FX_RAW_FB?85:224;
            s->decimate=fx_delay_decimation[x];
            s->gain=fx_delay_filter_gain[x];
            duration=fx_delay_duration[x];
        }else{
            unsigned k=fx_clip(bpm,40,240);
            if(p==FX_16)k*=3;
            else if(p==FX_12)k=k*9>>2;
            else if(p==FX_8)k=k*3>>1;
            k-=40;
            s->feedback=x;
            s->decimate=fx_tap_delay_decimation[k];
            s->gain=fx_tap_delay_filter_gain[k];
            duration=fx_tap_delay_duration[k];
        }
#ifdef SWARA_F12_DLY
#ifdef SWARA_F12_MODES
        if(!s->raw && !s->legacy)s->duration=duration;
#else
        if(!s->raw)s->duration=duration;
#endif
        else
#endif
        s->read=(s->write+1280u-duration)%1280u;
    }else if(p==FX_LOOP){
        if(y<128){
            s->hold=s->latched=0;
            s->record_x=x;s->decimate=fx_delay_decimation[x];
            s->duration=fx_delay_duration[x];s->gain=fx_delay_filter_gain[x];
            s->phase=0;
        }else if(s->recorded){
            if(s->hold){
                if(!s->latched){s->hold_y=y;s->latched=1;}
                if(y!=s->hold_y)s->hold=s->latched=0;
            }
            unsigned code=128-(x>>1)+(s->record_x>>1);
            unsigned k=fx_pitch_ratio[code],scale=fx_delay_phase_scaling[s->record_x];
            if(scale)k=k*scale>>16;
            s->increment=k?k:1;
            s->start=(s->write+1024u-s->duration)&1023u;
        }
    }else if(p==FX_PITCH)s->increment=fx_pitch_ratio[x];
}
#ifndef SWARA_F12_LIVE
static inline void fx_store(FxUnit *s,int value){
    int8_t code=(int8_t)fx_signed(value+128);
    s->line[s->write++]=code;
    if(s->write==1024){s->line[1024]=code;s->write=0;}
}
static inline int fx_code(FxUnit *s,int n){
    const int x=s->x,y=s->y;
    switch(s->program){
    case FX_DIST:{
        int folded=fx_blend(n,(int)fx_fold[n+2048]-2048,x);
        return fx_blend(folded,(int)fx_distortion[folded+2048]-2048,y);
    }
    case FX_CRUSH:
        if(s->counter>=s->decimate){s->counter=0;s->held=n&s->mask;}
        ++s->counter;
        return s->held;
    case FX_COMB_PLUS:case FX_COMB_MINUS:{
        int fb=fx_mul(s->line[s->read],y);
        s->line[s->write]=fx_clip((n>>4)+(s->program==FX_COMB_PLUS?fb:-fb),-128,127);
        n+=s->line[s->read]*16;
        s->read=(s->read+1)&1023u;s->write=(s->write+1)&1023u;
        return fx_clip(n,-2047,2047);
    }
    case FX_RING:{
        s->ring+=s->increment;
        unsigned i=s->ring>>8;
        int sine=fx_signed(128+(fx_mix(fx_sine[i],fx_sine[i+1],s->ring&255)>>8));
        return fx_blend(n,fx_mul(n,sine),y);
    }
    case FX_DELAY:case FX_FB:case FX_DUB:case FX_RAW_FB:case FX_RAW_DUB:
    case FX_16:case FX_12:case FX_8:case FX_3_16:
        if(s->counter>=s->decimate){
            s->counter=0;
            int fb=(s->raw?n>>4:s->input)+fx_mul(s->line[s->read],s->feedback);
            s->line[s->write]=fx_clip(fb,-128,127);
            s->held=s->line[s->read]*16;
            if(++s->read==1280)s->read=0;
            if(++s->write==1280)s->write=0;
        }
        if(!s->raw){
            s->input+=fx_mul((n>>4)-s->input,s->gain);
            s->output+=fx_mul(s->held-s->output,s->gain);
        }
        ++s->counter;
        return fx_clip(n+fx_mul(s->raw?s->held:s->output,y),-2047,2047);
    case FX_LOOP:{
        if(y<128){
            if(s->counter>=s->decimate){
                s->counter=0;fx_store(s,fx_clip(s->input,-128,127));s->recorded=1;
            }
            s->input+=fx_mul((n>>4)-s->input,s->gain);
            ++s->counter;
            return n;
        }
        if(!s->recorded || s->hold)return 0;
        unsigned i=(s->start+(s->phase>>8))&1023u;
        int v=fx_mix((uint8_t)s->line[i],(uint8_t)s->line[i+1],s->phase&255);
        s->phase=(s->phase+s->increment)&0xffffffu;
        if((s->phase>>8)>=s->duration)s->phase=(s->phase-(s->duration<<8))&0xffffffu;
        return (v>>4)-2048;
    }
    case FX_PITCH:{
        fx_store(s,n>>4);
        unsigned a=s->phase>>8,b=(a+512)&1023u;
        unsigned dist=(b+1024-s->write)&1023u;
        if(dist>=512)dist=1023-dist;
        int blend=fx_mix((uint8_t)s->line[a],(uint8_t)s->line[b],dist>>1)>>8;
        s->phase=(s->phase+s->increment)&0x3ffffu;
        return fx_blend(n,blend*16-2048,y);
    }
    default:return n;
    }
}

#endif

/* BoardPostDacFilter v03, same transposed sections and compensation, Q18 coefficients.
 * F09 uses the full signed product. Earlier builds split off 12 low bits.
 * Q20 state keeps nine more fractional bits than the signed 12-bit board. */
typedef struct { int z[4]; } FxDac;
static inline int fx_product(int a,int c){
#ifdef SWARA_F09
    return (int32_t)(((int64_t)a*c+(1<<17))>>18);
#else
    int hi=(a>>12)*c;
    return (hi+(((a&4095)*c)>>12)+32)>>6;
#endif
}
#ifndef SWARA_F12_LIVE
static inline int fx_dac(FxDac *d,int code){
    int *z=d->z;
    int n=code*512;
    int a=n+z[0];
    z[0]=fx_product(n,FX_0_B1)-fx_product(a,FX_0_A1)+z[1];
    z[1]=fx_product(n,FX_0_B2)-fx_product(a,FX_0_A2);
    int b=a+z[2];
    z[2]=fx_product(a,FX_1_B1)-fx_product(b,FX_1_A1)+z[3];
    z[3]=fx_product(a,FX_1_B2)-fx_product(b,FX_1_A2);
    return fx_product(b,FX_TRIM);
}
#endif
