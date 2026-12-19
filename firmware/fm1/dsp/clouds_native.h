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
// Native-rate adaptation Copyright 2026 MontroneDSP. SPDX-License-Identifier: MIT
// One 44.1 kHz tick per frame. The 32 kHz renderer is kept as a host reference.
#pragma once
#include "clouds.h"
#include "clouds_controls.h"

enum { CLOUD_WORDS=22572 };
typedef struct {
    int16_t *high;
    uint8_t *low;
#ifdef CLOUD_COMPARE_R2
    int bias,mask;
#endif
} CloudMemory;

#ifdef CLOUD_COMPARE_R2
// Host reference only. Existing samples retain their own
// precision until naturally replaced. The range is +/-8 in both modes.
static inline void native_format(CloudMemory *d,int fine){
    d->bias=fine?31:511;
    d->mask=fine?-1:-16;
}
#endif
static inline unsigned native_index(unsigned n){
    // Cursor and every complete offset are less than CLOUD_WORDS.
    return n<CLOUD_WORDS?n:n-CLOUD_WORDS;
}
static inline void native_write(CloudMemory *d,unsigned n,int a){
    unsigned i=native_index(n),shift=(i&1)*4;
#ifdef CLOUD_COMPARE_R2
    int q=((a+((a>>31)&d->bias))>>5)&d->mask;
    q=q< -524288?-524288:q>524287?(524287&d->mask):q;
#else
    // Fine only, signed Q16 in 20 bits. Truncate toward zero as in R2.
    int q=(a+((a>>31)&31))>>5; // truncate toward zero, including negative tails
    q=q< -524288?-524288:q>524287?524287:q;
#endif
    d->high[i]=(int16_t)(q>>4);
    uint8_t *pair=d->low+(i>>1);
    *pair=(uint8_t)((*pair&~(15u<<shift))|(((unsigned)q&15u)<<shift));
}
static inline int native_read(const CloudMemory *d,unsigned n){
    unsigned i=native_index(n);
    return d->high[i]*16+((d->low[i>>1]>>((i&1)*4))&15);
}
// Q16 delay to Q21 with Q15 weight. Even the full 20-bit rail-to-rail
// difference times 32767 fits the signed pair before rounding.
static inline int native_weight(int x,int f){
    return (int32_t)(((int64_t)x*f+(1<<9))>>10);
}
static inline int native_tap(const CloudMemory *d,unsigned base,int q,unsigned age){
    unsigned t=(unsigned)q>>15;
    int a=age>=t?native_read(d,base+t):0;
    int b=age>t?native_read(d,base+t+1):0;
    return a*32+native_weight(b-a,q&32767);
}
static inline int native_ap(CloudMemory *d,unsigned base,unsigned tail,int x,int sign,unsigned age){
    int delayed=age>=tail?native_read(d,base+tail):0;
    x+=sign*native_weight(delayed,22938);
    native_write(d,base,x);
    return delayed*32-sign*cloud_mul(x,22938);
}

// Match the time constant of each original low-pass position.
// Q15 round(1 - (1 - original / 32768) ^ (320 / 441)).
static const uint16_t native_pole[128]={
    30195,30017,29841,29671,29503,29340,29178,29020,
    28863,28710,28558,28409,28261,28115,27971,27829,
    27689,27548,27411,27273,27139,27004,26871,26739,
    26608,26478,26350,26221,26095,25969,25844,25720,
    25596,25474,25351,25231,25110,24991,24871,24753,
    24635,24518,24401,24286,24172,24056,23943,23829,
    23716,23603,23492,23380,23270,23159,23049,22939,
    22831,22723,22614,22507,22399,22293,22186,22080,
    21974,21869,21764,21660,21555,21452,21348,21245,
    21143,21040,20939,20837,20736,20634,20534,20433,
    20333,20233,20134,20034,19936,19838,19739,19641,
    19543,19446,19348,19252,19155,19059,18962,18866,
    18770,18675,18580,18485,18391,18296,18202,18108,
    18014,17920,17827,17734,17641,17548,17456,17363,
    17272,17180,17088,16997,16905,16815,16723,16633,
    16542,16452,16362,16272,16182,16093,16003,15914,
};
typedef struct {
    CloudCore core;
    int time,lp;
    int start[2],goal[2],step[2];
    unsigned period,left,sub;
} NativeCloud;
static inline void native_init(NativeCloud *b,int time,int lp){
    cloud_init(&b->core);
    b->goal[0]=3161088;   // 70 * 441/320 samples, Q15
    b->goal[1]=215857152; // 4780 * 441/320
    b->time=time;b->lp=lp;
    b->left=b->sub=0;
}
static inline int native_offset(int x,int factor){
    return (x>>13)*factor+(((x&8191)*factor+4096)>>13);
}
static inline void native_modulation(NativeCloud *b){
    // Retain the matched stmlib oscillators at exactly 1 kHz. Move each
    // read head continuously between updates instead of stepping at 1 kHz.
    if(!b->left){
        b->left=b->period=44+(b->sub==0);
        if(++b->sub==10)b->sub=0;
        b->start[0]=b->goal[0];b->start[1]=b->goal[1];
        // Q24 * (60 or 100) * (441/320) / 512 -> Q15.
        b->goal[0]=451584+native_offset(cloud_lfo_step(&b->core.lfo[0],67),1323);
        b->goal[1]=211341312+native_offset(cloud_lfo_step(&b->core.lfo[1],25),2205);
        for(unsigned j=0;j<2;j++)
            b->step[j]=((b->goal[j]-b->start[j])*256)/(int)b->period;
    }
    int t=(int)(b->period- --b->left);
    b->core.smear=b->start[0]+((b->step[0]*t+128)>>8);
    b->core.tank=b->start[1]+((b->step[1]*t+128)>>8);
}
static inline CloudStereo native_tick(NativeCloud *b,CloudMemory *d,int dry,int time,int lp){
    CloudCore *s=&b->core;
    unsigned p=s->cursor=s->cursor?s->cursor-1:CLOUD_WORDS-1;
    unsigned age=s->age;
    if(age<6590)++s->age;
    native_modulation(b);
    b->time=cloud_move(b->time,time,23);
    b->lp=cloud_move(b->lp,lp,20);
    // Scale each actual TAIL (length - 1) by 441/320, rounding once.
    // The following line starts two words after each tail as upstream.
    native_write(d,p+138,native_tap(d,p,s->smear,age));
    int a=cloud_mul(dry*128,6554);
    a=native_ap(d,p,154,a,1,age+138);
    a=native_ap(d,p+156,222,a,1,age);
    a=native_ap(d,p+380,331,a,1,age);
    int in=native_ap(d,p+713,548,a,1,age);
    int x=in+cloud_mul(native_tap(d,p+15981,s->tank,age),b->time);
    s->lp[0]+=cloud_mul(x-s->lp[0],b->lp);
    a=native_ap(d,p+1263,2277,s->lp[0],-1,age);
    a=native_ap(d,p+3542,2807,a,1,age);
    native_write(d,p+6351,a);
    int left=a;
    int y=age>=4699?native_read(d,p+6351+4699):0;
    x=in+native_weight(y,b->time);
    s->lp[1]+=cloud_mul(x-s->lp[1],b->lp);
    a=native_ap(d,p+11052,2635,s->lp[1],1,age);
    a=native_ap(d,p+13689,2290,a,-1,age);
    native_write(d,p+15981,a);
    // Double the uncompressed write signal, Q21 to Q15, preserve
    // the previous +/-3.75 return ceiling ahead of the live crossfade.
    return (CloudStereo){cloud_bound((left+16)>>5,122880),cloud_bound((a+16)>>5,122880)};
}
