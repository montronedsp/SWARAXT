/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>

static int render(FILE *audio){
    int32_t buf[512]={0};
    publish();app_audio(buf,256);
    assert(!filter_trip && !cloud_trip);
    int peak=0;
    for(int k=0;k<512;k+=2){
        assert(buf[k]==buf[k+1] && abs(buf[k])<=20480);
        if(abs(buf[k])>peak)peak=abs(buf[k]);
    }
    if(audio)assert(fwrite(buf,sizeof buf,1,audio)==1);
    return peak;
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"wb");assert(f);
    apply();instrument_boot();scan_library();
#ifndef SWARA_F11
    // Independent F10 control, manual selection of the exact source patch.
    browse[0]=12;page_to(LOAD);song_confirm();
#endif
    assert(filter_patch.on && loaded_program==12 && !strcmp(patch_name.text,"FLO BASS"));
    assert(!sound_dirty && !pattern_dirty && !step_only && !arp_enabled && seq_lock);
    assert(!mono.count && !clk_run && !clk_req && !bank.generation);
    int peak=0;
    for(int k=0;k<=124+11515;k++){
        if(k==3)play(53,110);
        if(k==124)stop(53);
        int level=render(k<520?f:NULL);
        if(k<3)assert(!level);
        if(level>peak)peak=level;
        if(k>=124 && k<124+11515)assert(!quiet());
    }
    assert(quiet() && peak>0 && !fclose(f));
    assert(!host_blob[0][0] && !host_blob[1][0]);
    printf("PASS Flo bass N53, peak %d, original 11515-block release and no writes\n",peak);
}
