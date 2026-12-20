// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// First reproduce the reported display using injected ticks, then exercise
// the same real application with clock injection disabled. No device timing.
#define main simulator_main
#include "swara.c"
#include "filter_control.h"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int32_t pcm[512];
static void render(void){
    publish();
    memset(pcm,0,sizeof pcm);
    app_audio(pcm,256);
}
int main(int argc,char **argv){
    assert(argc==2);
    char peakline[24]="ISR max ";
    format_peak(peakline,4132*24);
    assert(!strcmp(peakline,"ISR max 4132 us 71%"));
    assert(filter_patch.cut==222 && filter_patch.res==9 && !filter_patch.on);
    page_to(MODE_PAGE);host_enc[MODE_ENCODER]=1;controls(0);
    for(int i=0;i<870;++i){render();assert(classic_running && !filter_trip && !board.excited && !first_note);}
    play(53,110);
    FILE *f=fopen(argv[1],"wb");assert(f);
    unsigned peak=0;
    for(int i=0;i<384;++i){
        if(i==192)stop(53);
        render();
        assert(first_note==53 && !filter_trip && board.excited);
        if(i==10){
            assert(held_cv.cutoff==200 && held_cv.resonance==36);
#ifdef SWARA_F03_PREVIEW
            assert(preview_local((hot.gain[16*200]+128)>>8,(hot.res[36]+512)>>10));
#endif
        }
        for(int j=0;j<512;j+=2){
            unsigned y=pcm[j]<0?-pcm[j]:pcm[j];
            if(y>peak)peak=y;
            assert(pcm[j]==pcm[j+1] && y<29491);
            int16_t v=pcm[j];assert(fwrite(&v,sizeof v,1,f)==1);
        }
    }
    assert(!fclose(f) && peak>1000);
    printf("PASS five seconds idle, default N53 onset and tail, 98304 PCM samples peak %u\n",peak);
    for(int j=0;j<512;++j)pcm[j]=3200;
    profile_record(0,19,100);
    simulated_cost=96000;
    assert(!trial_sample(&slots[current],0,240,0,pcm));
    assert(filter_trip==241 && trip_note==53 && trip_share==19);
    assert(pcm[414]==3200 && pcm[416]==3100 && pcm[478]==0);
    page_to(FILTER);screen(1);write_ppm_as("build/host/limit-n53.ppm");
    simulated_cost=0;render();
    for(int j=0;j<512;++j)assert(!pcm[j]);
    clear_all();render();assert(filter_trip);
    page_to(MODE_PAGE);host_enc[MODE_ENCODER]=-1;controls(0);render();
    assert(!filter_trip && !classic_running);
    puts("PASS simulated N53 19/81 trip at 240, ramp and Dry recovery. Display checks only.");
}
