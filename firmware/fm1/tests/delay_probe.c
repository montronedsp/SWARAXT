/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Host-only board analysis. Inputs are signed Fine codes. The isolated return
 * is the real mixed stream minus a separately conditioned dry control. */
#include <stdint.h>
#include <string.h>
#include "effects_fine.h"
static FxFine bus;
static FxUnit unit;
static int dc_out(int n,int *dc){
    int v=n*16384-*dc;
    *dc+=(int)(((int64_t)v*1673+(1<<23))>>24);
    return fx_clip(fm_trunc(v,14),-20480,20480);
}
void dly_params(int p,int x,int bpm,int *out){
    FxUnit u={0};fx_reset(&u,p);fx_configure(&u,x,255,bpm);
    out[0]=(1280-u.read)%1280;
    out[1]=u.decimate;out[2]=u.feedback;out[3]=fine_poles[u.gain];
}
void dly_render(int p,int x,int y,int bpm,const int16_t *src,int len,int32_t *dst){
    memset(&bus,0,sizeof bus);fx_reset(&unit,p);
    fx_configure(&unit,x,y,bpm);fine_configure(&bus,&unit);
    FxDac mixed={{0}},dry={{0}};
    int a=0,b=0;
    for(int i=0;i<len;i++){
        int n=src[i],z=fine_code(&bus,&unit,n);
        int m=fine_dac(&mixed,z),d=fine_dac(&dry,n);
        int q=dc_out(fx_clip(fm_trunc(m,7),-20480,20480),&a);
        int r=dc_out(fx_clip(fm_trunc(d,7),-20480,20480),&b);
        dst[5*i]=z-n;dst[5*i+1]=m-d;dst[5*i+2]=q-r;dst[5*i+3]=q;dst[5*i+4]=z;
    }
}
