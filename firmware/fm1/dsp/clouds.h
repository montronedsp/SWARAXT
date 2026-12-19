// Copyright 2014 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// Fixed-point port Copyright 2026 MontroneDSP. SPDX-License-Identifier: MIT
// Clouds reverb.h, fx_engine.h, granular_processor.cc and stmlib cosine.
// All audio values Q21, signed delay words Q12, coefficients Q15.
// Supported compilers implement arithmetic signed right shift.
#pragma once
#include <stdint.h>
#if (-1 >> 1) != -1
#error Arithmetic signed right shift required
#endif
enum { CLOUD_SIZE=16384, CLOUD_MASK=CLOUD_SIZE-1 };
typedef struct { int l,r; } CloudStereo;

// The stmlib resonator runs at 1 kHz. A single fixed Q scale loses
// phase at its zero crossings. Keep 24 significant bits at each of its
// two rounding points, using integer block scaling. Value = m * 2^-q.
typedef struct { int m,q; } CloudWord;
typedef struct { CloudWord x,y; } CloudLfo;
static inline unsigned cloud_abs(int x){return x<0?0u-(unsigned)x:(unsigned)x;}
static inline unsigned cloud_even(unsigned v,unsigned bits){
    return (v+((1u<<(bits-1))-1u)+((v>>bits)&1u))>>bits;
}
static inline int cloud_align(CloudWord v,int q){
    // Six extra bits. Jam a nonzero shifted-out tail into the low bit.
    int d=v.q-q;
    unsigned a=cloud_abs(v.m)<<6;
    if(d>0)a=d>=30?(a!=0):((a>>d)|((a<< (32-d))!=0));
    return v.m<0?-(int)a:(int)a;
}
static inline CloudWord cloud_diff(CloudWord a,CloudWord b){
    int q=a.q<b.q?a.q:b.q;
    int x=cloud_align(a,q)-cloud_align(b,q);
    if(!x)return (CloudWord){0,80};
    unsigned m=cloud_abs(x);
    int s=8-__builtin_clz(m);
    m=s>0?cloud_even(m,s):m<<-s;
    if(m==(1u<<24)){m>>=1;++s;}
    return (CloudWord){x<0?-(int)m:(int)m,q+6-s};
}
static inline int cloud_lfo_step(CloudLfo *s,unsigned k){
    // Pinned approximate coefficients are exactly 2 - k / 2^23.
    CloudWord p=s->x;
    unsigned a=cloud_abs(p.m);
    unsigned small=a-(1u<<23)<=k/2;
    unsigned m=(a<<small)-cloud_even(a*k,24-small);
    if(m==(1u<<24)){m>>=1;small=0;}
    p.q+=((int)small-1);
    p.m=p.m<0?-(int)m:(int)m;
    CloudWord next=cloud_diff(p,s->y);
    s->y=s->x;s->x=next;
    // The tiny excursion outside [0,1] in the original is intentional.
    // The phase bound also contains any long-run oscillator fault.
    int shift=s->y.q-24;
    if(shift<0 || next.q<24){
        s->x=(CloudWord){8388608,24};s->y=(CloudWord){16777216-(int)k,25};
        return 16777216;
    }
    return 8388608+(shift>=25?0:(s->y.m>>shift));
}
typedef struct {
    CloudLfo lfo[2];
    int smear,tank,lp[2];
    unsigned cursor,age;
} CloudCore;
static inline void cloud_init(CloudCore *s){
    s->cursor=s->age=0;
    s->lp[0]=s->lp[1]=0;
    s->lfo[0].x=s->lfo[1].x=(CloudWord){8388608,24};
    s->lfo[0].y=(CloudWord){16777216-67,25};
    s->lfo[1].y=(CloudWord){16777216-25,25};
    s->smear=70*32768-4;
    s->tank=4780*32768;
}
// |x| < 2^28, 0 <= k <= 32768. Q15 rounded once, ties toward +infinity.
static inline int cloud_mul(int x,int k){
    return (int32_t)(((int64_t)x*k+(1<<14))>>15);
}
static inline int16_t cloud_store(int a){
    // C division truncates toward zero, including negative values.
    int x=(a+((a>>31)&511))>>9;
    return (int16_t)(x>32767?32767:x< -32768?-32768:x);
}
static inline int cloud_tap(const int16_t *d,unsigned p,unsigned base,int q,unsigned age){
    unsigned t=(unsigned)q>>15;
    int f=q&32767;
    unsigned i=p+base+t;
    int a=age>=t?d[i&CLOUD_MASK]:0;
    int b=age>t?d[(i+1)&CLOUD_MASK]:0;
    // Worst difference 65535 times 32767 still fits a signed word.
    return a*512+(((b-a)*f+32)>>6);
}
static inline int cloud_ap(int16_t *d,unsigned p,unsigned base,unsigned tail,
                           int a,int sign,unsigned age){
    int delayed=age>=tail?d[(p+base+tail)&CLOUD_MASK]:0;
    // Read with +/-0.7, compress the sum, then scale the *uncompressed* sum.
    // |a| < 50 full scales after the read, the split multiply stays in range.
    int b=delayed*512;
    a+=sign*((delayed*22938+32)>>6);
    d[(p+base)&CLOUD_MASK]=cloud_store(a);
    return b-sign*cloud_mul(a,22938);
}
// Ring bases include one unused word per reservation. A TAIL tap is
// length - 1. Age gates stale data after reset without clearing 32 KiB.
static inline CloudStereo cloud_tick(CloudCore *s,int16_t *d,int sum,int time,int lp){
    unsigned p=s->cursor=(s->cursor-1)&CLOUD_MASK;
    unsigned age=s->age;
    if(age<4782)++s->age;
    if(!(p&31)){
        int u=cloud_lfo_step(&s->lfo[0],67);
        int v=cloud_lfo_step(&s->lfo[1],25);
        s->smear=10*32768+((u*60+256)>>9);
        // Binary32 offset near 4680 has 1/2048-sample spacing.
        s->tank=4680*32768+(((v*100+4096)>>13)*16);
    }
    d[(p+100)&CLOUD_MASK]=cloud_store(cloud_tap(d,p,0,s->smear,age));
    int a=cloud_mul(sum,6554);
    // Offset 100 is overwritten every frame, so AP1's tail needs 12 samples.
    a=cloud_ap(d,p,0,112,a,1,age+100);
    a=cloud_ap(d,p,114,161,a,1,age);
    a=cloud_ap(d,p,277,240,a,1,age);
    int in=cloud_ap(d,p,519,398,a,1,age);
    int x=in+cloud_mul(cloud_tap(d,p,11602,s->tank,age),time);
    s->lp[0]+=cloud_mul(x-s->lp[0],lp);
    a=cloud_ap(d,p,919,1652,s->lp[0],-1,age);
    a=cloud_ap(d,p,2573,2037,a,1,age);
    d[(p+4612)&CLOUD_MASK]=cloud_store(a);
    int left=a*2;
    int y=age>=3410?d[(p+4612+3410)&CLOUD_MASK]:0;
    x=in+cloud_mul(y*512,time);
    s->lp[1]+=cloud_mul(x-s->lp[1],lp);
    a=cloud_ap(d,p,8024,1912,s->lp[1],1,age);
    a=cloud_ap(d,p,9938,1662,a,-1,age);
    d[(p+11602)&CLOUD_MASK]=cloud_store(a);
    return (CloudStereo){left,a*2};
}
