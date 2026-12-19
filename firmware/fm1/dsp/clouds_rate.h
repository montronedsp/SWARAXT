/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Host comparison only. The R2 device has no rate conversion. */
#pragma once
#include "clouds.h"
#include "cloud_src.h"

// The rational clock jumps between distant ROM rows on every frame.
// Copy both complete Q14 banks once, before the first active snapshot.
// No coefficient approximation or flash reads in the convolution loops.
static int16_t cloud_send_taps[320][24]
#if defined(SWARA_F09) && !defined(DINGHY_HOST)
    __attribute__((section(".pool.clouds"),aligned(4)))
#endif
    ;
static int16_t cloud_return_taps[441][18];
static inline void cloud_prepare(void){
    memcpy(cloud_send_taps,cloud_down,sizeof cloud_send_taps);
    memcpy(cloud_return_taps,cloud_up,sizeof cloud_return_taps);
}

typedef struct {
    CloudCore core;
    int16_t input[48];
    CloudStereo wet[38];
    unsigned in_pos,out_pos,phase;
    int time,lp;
} CloudBus;
#include "clouds_controls.h"
static inline CloudStereo cloud_rate(CloudBus *b,int16_t *d,int dry,int time,int lp){
    unsigned i=b->in_pos=b->in_pos?b->in_pos-1:23;
    b->input[i]=b->input[i+24]=(int16_t)dry;
    unsigned p=b->phase+320;
    if(p>=441){
        p-=441;
        const int16_t *h=cloud_send_taps[p],*x=b->input+i;
        int n=0;
        // |dot| <= 32768 * 27908. Q29 mono to Q21 L+R.
        // PI32v2 ignores unroll hints at -Os. Six taps per iteration.
        for(int k=0;k<24;k+=6){
            n+=x[k]*h[k]+x[k+1]*h[k+1]+x[k+2]*h[k+2]
              +x[k+3]*h[k+3]+x[k+4]*h[k+4]+x[k+5]*h[k+5];
        }
        b->time=cloud_move(b->time,time,32);
        b->lp=cloud_move(b->lp,lp,24);
        CloudStereo w=cloud_tick(&b->core,d,(n+64)>>7,b->time,b->lp);
        // Q14 with headroom through +/-3.75. |dot| <= 61440 * 27686.
        w.l=cloud_bound((w.l+64)>>7,61440);
        w.r=cloud_bound((w.r+64)>>7,61440);
        unsigned j=b->out_pos=b->out_pos?b->out_pos-1:18;
        b->wet[j]=b->wet[j+19]=w;
    }
    b->phase=p;
    // The requested time advances by p/441 past the latest tank sample.
    // The bank encodes positive delay. Complement the phase and carry a
    // whole history sample at exact phase zero for a constant 9-tick lag.
    const int16_t *g=cloud_return_taps[p?441-p:0];
    const CloudStereo *w=b->wet+b->out_pos+(p==0);
    int l=0,r=0;
    for(int k=0;k<18;k+=3){
        l+=w[k].l*g[k]+w[k+1].l*g[k+1]+w[k+2].l*g[k+2];
        r+=w[k].r*g[k]+w[k+1].r*g[k+1]+w[k+2].r*g[k+2];
    }
    return (CloudStereo){(l+4096)>>13,(r+4096)>>13};
}
