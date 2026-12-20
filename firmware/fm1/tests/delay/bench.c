// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#define main simulator_main
#include "swara.c"
#undef main
#include <time.h>
#include <stdio.h>
#include <assert.h>
static long long nanos(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC_RAW,&t);
    return (long long)t.tv_sec*1000000000+t.tv_nsec;
}
int main(int argc,char **argv){
    assert(argc==4);
    int program=atoi(argv[1]),edit=atoi(argv[2]);
    FILE *f=fopen(argv[3],"wb");assert(f);
    apply();instrument_boot();scan_library();fm1_ms=2050;
    recall_xt(12);filter_patch.on=1;filter_patch.res=52;
    pair.motion.fx=(FxPatch){program,99,44,program!=0};
    space=(CloudPatch){80,127,30,1};
    controls(1u<<BTN_PLAY);
    int side=0;
    for(int j=0;j<1750;j++){
        if(edit)pair.motion.fx.x=(j*11+23)&127;
        int32_t pcm[512]={0};
        publish();
        long long a=nanos();app_audio(pcm,256);
        long long b=nanos();cloud_service();long long c=nanos();
        seq_output();fm1_ms+=6;
        assert(!filter_trip && !cloud_trip && clk_run && cloud_done==cloud_posted);
        if(j>=250){
            assert(fx.unit.program==program && cloud_busy && filter_patch.on);
            printf("%lld,%lld,%lld\n",b-a,c-b,c-a);
            assert(fwrite(pcm,sizeof pcm,1,f)==1);
            for(unsigned k=0;k<512;k+=2)side|=pcm[k]-pcm[k+1];
        }
    }
    assert(side && !fclose(f));
}
