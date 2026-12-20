/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Fixed-point evaluation of the SWARA XT Classic Eco signal chain.
 * Q23 state and signal path with separate CV, FIR and preview grids.
 * No helper runtime, floating point or allocation. */
#pragma once
#include "classic_rom.h"

typedef struct {
    uint8_t cutoff,resonance,vca;
#ifdef SWARA_F06
    uint8_t fraction;
#endif
} BoardCv;
static inline int32_t board_q16(BoardCv cv){
    int32_t q=cv.cutoff*65536;
#ifdef SWARA_F06
    q+=cv.fraction*256;
#endif
    return q;
}
typedef struct { int32_t state,error; } Coupling;
#ifdef SWARA_F03_COMPACT
typedef struct { int32_t sum[5],delay[5][8],history[512]; } ClassicTail;
#endif
typedef struct {
    int32_t pole[4],last,inputLow,iv,outLow;
    Coupling in,comp,shared,out;
    int32_t cutoff,resonance,amplitude;
    int32_t input[512],odd[512],even[128];
    BoardCv align[128];
    unsigned head;
    uint8_t primed,excited;
#ifdef SWARA_F03_COMPACT
    ClassicTail upTail,downTail;
#endif
} Classic;
enum { FQ=8388608 };
#if (-1 >> 1) != -1
#error The fixed point kernel needs arithmetic right shifts
#endif

static inline int32_t rails(int32_t x,int32_t max){
    return x>max?max:(x< -max?-max:x);
}
/* Products stay under 64 Q23 units. The F09 target emits a native signed
 * register-pair MAC. Same positive half-LSB bias and arithmetic floor
 * as the earlier 12-bit split, including negative ties. */
static inline int32_t qm(int32_t a,int32_t b){
#ifdef SWARA_F09
    return (int32_t)(((int64_t)a*b+(1<<22))>>23);
#else
    int32_t h=a>>12,k=b>>12,x=a&4095,y=b&4095;
    return h*k*2 + ((h*y+x*k+((x*y)>>12)+1024)>>11);
#endif
}
static inline int32_t lerp_q(const int32_t *p,int32_t f,int bits){
    return p[0]+(((p[1]-p[0])*f+(1<<(bits-1)))>>bits);
}
/* The flash image remains the authenticated positive half of each curve.
 * Reflect into the FM-1's buffer pool once, from the foreground before
 * publishing Classic. No flash-table traffic in the oversampled loop. */
typedef struct {
#ifdef SWARA_F12_DLY
    // Each signed table is exactly odd. Keep the positive knots and the
    // final guard knot in resident RAM. No extra flash reads in the ISR.
    int32_t first[6144+2],later[6144+2],feedback[8192+2],vca[6144+2];
#else
    int32_t first[2*6144+2],later[2*6144+2],feedback[2*8192+2],vca[2*6144+2];
#endif
    int32_t gain[4082],res[256],amp[256],taps[128];
} ClassicTables;
static ClassicTables hot
#if defined(SWARA_F03) && !defined(DINGHY_HOST)
    __attribute__((section(".pool.classic"),aligned(8)))
#endif
    ;
static void reflect(int32_t *p,const int32_t *lut,int n){
#ifdef SWARA_F12_DLY
    for(int i=0;i<=n;++i)p[i]=lut[i];
    p[n+1]=lut[n];
#else
    for(int i=0;i<=n;++i){
        p[n+i]=lut[i];
        p[n-i]=-lut[i];
    }
    p[2*n+1]=lut[n];
#endif
}
#ifdef SWARA_F03_PREVIEW
#include "classic_preview.h"
#endif
static void classic_prepare(void){
    reflect(hot.first,ota1,6144);
    reflect(hot.later,ota234,6144);
    reflect(hot.feedback,feedback_curve,8192);
    reflect(hot.vca,vca_curve,6144);
#ifdef SWARA_F03_PREVIEW
    preview_pack(preview.first,hot.first,6144,2);
    preview_pack(preview.later,hot.later,6144,2);
    preview_pack(preview.feedback,hot.feedback,4096,4);
#endif
    for(int i=0;i<=4080;++i)hot.gain[i]=cv_gain[i];
    hot.gain[4081]=cv_gain[4080];
    for(int i=0;i<256;++i){hot.res[i]=res_drive[i];hot.amp[i]=vca_drive[i];}
    for(int i=0;i<128;++i)hot.taps[i]=odd_phase[i];
}
/* Floor-index on both sides of zero. Negative half ties round down as
 * in the original sign-magnitude interpolation. The extra endpoint makes
 * the second read valid even at the positive rail. */
static inline int32_t bipolar(const int32_t *zero,int32_t x,int bits){
#ifdef SWARA_F12_DLY
    // x is bounded to +/-24 Q23. Rounding the magnitude then restoring
    // its sign gives exactly the original negative half-tie rule.
    int32_t mag=x<0?-x:x;
    const int32_t *p=zero+(mag>>bits);
    int32_t f=mag&((1<<bits)-1);
    int32_t y=p[0]+(((p[1]-p[0])*f+(1<<(bits-1)))>>bits);
    return x<0?-y:y;
#else
    const int32_t *p=zero+(x>>bits);
    int32_t f=x&((1<<bits)-1);
    return p[0]+(((p[1]-p[0])*f+(1<<(bits-1))+(x>>31))>>bits);
#endif
}
#ifdef SWARA_F12_DLY
#define CLASSIC_ZERO(table,radius) (table)
#else
#define CLASSIC_ZERO(table,radius) ((table)+(radius))
#endif
static inline int32_t center_tap(int32_t x){
    // FIR_CENTER = 1 + 3 / 2^23. The two inputs are bounded by 8 Q23.
    return x+((x*(FIR_CENTER-FQ)+(FQ/2))>>23);
}
static inline int32_t low(int32_t *s,int32_t x,int32_t g){
    int32_t w=qm(x-*s,g);
    *s+=2*w;
    return *s-w;
}
/* Slow coupling poles carry the discarded fractional increment forward.
 * For g <= 11310, even the low partial plus remainder fits a signed word. */
static inline int32_t high(Coupling *p,int32_t x,int32_t g){
    const int32_t d=x-p->state;
    const int32_t bottom=(d&65535)*g+p->error;
    const int32_t top=(d>>16)*g+(bottom>>16);
    const int32_t v=(top+64)>>7;
    p->error=(top-v*128)*65536+(bottom&65535);
    p->state+=2*v;
    return d-v;
}
static inline int32_t approach(int32_t old,int32_t target,int32_t a){
    int32_t d=target-old;
    return d>=-16 && d<=16?target:old+qm(d,a);
}
static inline void advance_cv(Classic *s,const BoardCv *cv){
    s->cutoff=approach(s->cutoff,board_q16(*cv),CV_C);
    s->resonance=approach(s->resonance,hot.res[cv->resonance],CV_R);
    s->amplitude=approach(s->amplitude,hot.amp[cv->vca],CV_A);
}
static inline int32_t classic_step(Classic *s,int32_t x,const BoardCv *cv){
    advance_cv(s,cv);
    const int32_t g=lerp_q(hot.gain+(s->cutoff>>12),s->cutoff&4095,12);
    const int32_t mixer=low(&s->inputLow,high(&s->in,qm(x,IN_VOLTS),AC_IN),IN_RC);
    const int32_t comp=qm(high(&s->comp,mixer,AC_COMP),COMP_RATIO);
    const int32_t dry=qm(mixer,INPUT_R);
    const int32_t a=s->pole[0],b=s->pole[1],c=s->pole[2],d=s->pole[3];
    int32_t estimate=s->last;
#ifdef SWARA_F03_PREVIEW
    if(s->resonance)estimate=preview_estimate(s,dry,comp,g);
    int pass=4; // Only the original full-resolution commit remains.
#else
    int pass=0;
#endif
    for(;;++pass){
        int32_t u=dry;
        if(s->resonance){
            // Exact Q23 product with the small AC coefficient, split at bit 16.
            int32_t del=estimate-s->shared.state;
            int32_t top=(del>>16)*AC_SHARED+(((del&65535)*AC_SHARED)>>16);
            int32_t arg=comp-(del-((top+64)>>7));
            u+=qm(s->resonance,bipolar(CLASSIC_ZERO(hot.feedback,8192),rails(arg,16*FQ),14));
        }
        int32_t wa=qm(g,bipolar(CLASSIC_ZERO(hot.first,6144),rails(u-a,24*FQ),15));
        u=rails(a+wa,5*FQ);
        // Later stages see a clipped ±5 V buffer and a ±8 V state.
        int32_t wb=qm(g,bipolar(CLASSIC_ZERO(hot.later,6144),u-b,15));
        u=rails(b+wb,5*FQ);
        int32_t wc=qm(g,bipolar(CLASSIC_ZERO(hot.later,6144),u-c,15));
        u=rails(c+wc,5*FQ);
        int32_t wd=qm(g,bipolar(CLASSIC_ZERO(hot.later,6144),u-d,15));
        u=rails(d+wd,5*FQ);
        // A converged preview would otherwise be evaluated again with
        // exactly the same estimate, coefficients and initial states.
        if(pass==4 || u==estimate || !s->resonance){
            s->pole[0]=rails(a+2*wa,8*FQ);
            s->pole[1]=rails(b+2*wb,8*FQ);
            s->pole[2]=rails(c+2*wc,8*FQ);
            s->pole[3]=rails(d+2*wd,8*FQ);
            s->last=u;
            break;
        }
        estimate+=qm(RELAX_R,u-estimate);
    }
    int32_t coupled=high(&s->shared,s->last,AC_SHARED);
    int32_t v=qm(s->amplitude,bipolar(CLASSIC_ZERO(hot.vca,6144),rails(coupled,12*FQ),14));
    int32_t out=high(&s->out,low(&s->iv,v,IV_RC),AC_OUT);
    return rails(qm(low(&s->outLow,out,OUT_RC),OUT_GAIN),8*FQ);
}

#ifdef SWARA_F03_COMPACT
#include "compact_fir.h"
#else
/* Both symmetric FIRs need the same 128 coefficients. The odd output
 * history still ends before the new odd sample. Read it alongside the
 * input history, retaining each tap's original rounding before summing. */
static __attribute__((noinline)) int32_t fractional(const int32_t *x,const int32_t *y,int32_t *down,const int32_t *coeff){
    int32_t up=0,lo=0;
    #define FIR_TAP(j,n) do { \
        int32_t k=coeff[j]; \
        up+=(k*(x[j]+x[255-(j)])+(1<<(6+(n))))>>(7+(n)); \
        lo+=(k*(y[j]+y[255-(j)])+(1<<(5+(n))))>>(6+(n)); \
    } while(0)
    #define FIR_2(j,n) FIR_TAP(j,n); FIR_TAP((j)+1,n)
    #define FIR_4(j,n) FIR_2(j,n); FIR_2((j)+2,n)
    #define FIR_8(j,n) FIR_4(j,n); FIR_4((j)+4,n)
    for(int j=0;j<64;j+=2){ FIR_2(j,7); }
    for(int j=64;j<96;j+=2){ FIR_2(j,6); }
    for(int j=96;j<112;j+=2){ FIR_2(j,5); }
    FIR_8(112,4);
    FIR_4(120,3);
    FIR_2(124,2);
    FIR_TAP(126,1);
    FIR_TAP(127,0);
    #undef FIR_8
    #undef FIR_4
    #undef FIR_2
    #undef FIR_TAP
    *down=lo;
    return up;
}
#endif
static inline void fir_push(int32_t *x,unsigned pos,int32_t value){
    x[pos]=x[pos+256]=value;
}
static inline BoardCv delayed_cv(Classic *s,BoardCv target){
    if(!s->primed){
        s->primed=1;
        s->cutoff=board_q16(target);
        s->resonance=hot.res[target.resonance];
        BoardCv initial=target;initial.vca=0;
        for(int i=0;i<128;i++)s->align[i]=initial;
    }
    const unsigned j=s->head,h=j&127;
    const BoardCv cv=s->align[h];
    s->align[h]=target;
    s->head=(j-1u)&255;
    return cv;
}
static inline void pristine_frame(Classic *s,BoardCv cv){
    advance_cv(s,&cv);
    advance_cv(s,&cv);
}
static inline int32_t classic_process(Classic *s,int32_t input,BoardCv target){
    const unsigned j=s->head,h=j&127;
    const BoardCv cv=delayed_cv(s,target);
    // Before the first excitation all audio states, fractional remainders
    // and both histories are exactly zero. CVs still advance at 2x and
    // their 128-frame delay advances even while the signal path is idle.
    // Once excited, never infer silence from a closed VCA or a zero input.
    if(!s->excited){
        if(!input){
            pristine_frame(s,cv);
            return 0;
        }
        s->excited=1;
    }
    // Q15 input at unity, Q13 odd history with fourfold output headroom.
    fir_push(s->input,j,(input+128)>>8);
    const int32_t *in=s->input+j;
    int32_t down;
#ifdef CLASSIC_TIMING
    // A sparse sample of the two expensive stages in this interrupt.
    // These readings only diagnose a trip. The full interrupt counter and
    // the independent elapsed-time guard remain authoritative.
    const int probe=(j&15)==0;
    uint32_t start=0,split=0;
    if(probe)start=profile_ticks();
#endif
#ifdef SWARA_F03_COMPACT
    int32_t up=fractional(s,j,&down);
#else
    int32_t up=fractional(in,s->odd+j+1,&down,hot.taps);
#endif
#ifdef CLASSIC_TIMING
    if(probe)split=profile_ticks();
#endif
    int32_t even=classic_step(s,center_tap(in[128]*256),&cv);
    int32_t odd=classic_step(s,up,&cv);
#ifdef CLASSIC_TIMING
    if(probe)profile_record(start,split,profile_ticks());
#endif
    int32_t out=((center_tap(s->even[h])+1)>>1)+down;
    s->even[h]=even;
    fir_push(s->odd,j,rails((odd+512)>>10,32768));
    return out;
}
