/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
    assert(argc==3);
    int id=atoi(argv[1]);
    FILE *f=fopen(argv[2],"wb");assert(f);
    apply();instrument_boot();scan_library();fm1_ms=2050;
    recall_xt(id);filter_patch.on=1;assert(!pair.motion.fx.on);
    controls(1u<<BTN_PLAY);
    int peak=0;unsigned steps=0;
    for(int j=0;j<1034;j++){
        if(id==10){filter_patch.cut=42+((j*3)%352<176?(j*3)%352:351-(j*3)%352);filter_patch.res=52;}
        int32_t pcm[512]={0};
        publish();app_audio(pcm,256);seq_output();cloud_service();fm1_ms+=6;
        assert(!filter_trip && !cloud_trip && clk_run);
        steps|=1u<<(playhead&15);
        for(int i=0;i<512;i+=2){
            assert(pcm[i]==pcm[i+1]);
            int16_t v=pcm[i];if(abs(v)>peak)peak=abs(v);
            assert(fwrite(&v,2,1,f)==1);
        }
    }
    assert(peak>32 && (steps&(steps-1)) && !fclose(f));
    printf("PASS program %d %s, internal %d BPM, steps %x, peak %d\n",id,patch_name.text,cfg.tempo,steps,peak);
}
