// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#define main host_main
#include "swara.c"
#include "filter_control.h"
#undef main
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <string.h>

static int32_t pcm[512];
static unsigned peak;
static void render(void){
    publish();memset(pcm,0,sizeof pcm);app_audio(pcm,256);
    for(int j=0;j<512;j+=2){
        assert(pcm[j]==pcm[j+1]);
        unsigned n=(unsigned)abs(pcm[j]);
        if(n>peak)peak=n;
        assert(n<29491);
    }
}
static void silent(void){
    for(int j=0;j<512;j++)assert(!pcm[j]);
}
static void mode(int on){
    page_to(MODE_PAGE);host_enc[MODE_ENCODER]=on?1:-1;controls(0);
}
static uint64_t stamp(void){
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static int order(const void *a,const void *b){
    uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;
    return (x>y)-(x<y);
}
int main(void){
    char peakline[24]="ISR max ";
    format_peak(peakline,1194*24);
    assert(!strcmp(peakline,"ISR max 1194 us 20%"));
    format_peak(peakline,69659);
    assert(!strcmp(peakline,"ISR max 2902 us 49%"));
    format_peak(peakline,69660);
    assert(!strcmp(peakline,"ISR max 2902 us 50%"));
    format_peak(peakline,96000);
    assert(!strcmp(peakline,"ISR max 4000 us 68%"));
    format_peak(peakline,139320);
    assert(!strcmp(peakline,"ISR max 5805 us 100%") && text_w(&FONT_S,peakline)<=240);
    assert(text_w(&FONT_L,"Muted N127")<=240);
    assert(!filter_patch.on && !dirty);
    double last=0;
    for(int q=0;q<255;q++){
        filter_patch.cut=q;
        char buf[4][6];const char *v[4],*labels[4];
        board_strip(FILTER,labels,v,buf);
        double value=atof(v[0]);
        assert(value>last && text_w(&FONT_S,v[0])<=58);
        assert(abs((int)(10*value+.5)-(int)panel_tenths[q])<=5);
        last=value;
        for(int note=1;note<128;note++)for(int duo=0;duo<2;duo++){
            mono.patch.note=note;pair.op=duo?9:0;
            BoardCv c=classic_cv(&filter_patch,&mono.patch,&pair,181);
            int native=limit(((q+1)/2+(duo?0:note-64))*128,0,16383);
            assert(c.cutoff==limit((native>>6)-(q%2),0,255) && c.vca==181);
        }
    }
    assert(panel_tenths[254]==200000);
    pair=(DualPatch)DUAL_INIT;mono.patch=(SwControls)SW_DEFAULTS;
    play(56,100);mode(1);assert(!filter_patch.on);render();
    clear_all();render();silent();
    mode(1);render();assert(classic_running && !filter_trip);
#ifdef SWARA_F12_RC
    assert(dirty); // An explicit switch to Classic is a GLOBAL edit.
    dirty=0;
#endif
    assert(!board.excited && !first_note);
    // Poison the queued bytes between callbacks. Even non-neutral data
    // must not cross the physical note-admission boundary.
    assert(voice.remaining>0);
    memset(engine_audio.block,255,sizeof engine_audio.block);
    for(int i=0;i<256;i++){
        filter_patch.cut=(i*17)%255;filter_patch.res=i&63;
        render();silent();assert(!board.excited && !filter_trip && !first_note);
        assert(!profile_fir && !profile_circuit);
    }
    filter_patch.cut=254;filter_patch.res=9;
    page_to(HOME);
    uint8_t channel=cfg.ch,clock=cfg.internal;
    host_enc[ENC_KNOB1]=-50;host_enc[ENC_KNOB2]=40;controls(0);
    assert(filter_patch.cut==204 && filter_patch.res==49 && !dirty && cfg.ch==channel && cfg.internal==clock);
    play(55,122);render();
    assert(board.excited && first_note==55);
    assert(pcm[0]==0);mode(0);assert(filter_patch.on);
    for(int i=0;i<32;i++)render();
    assert(peak>1000);
    // Simulate Timer4 wrap, below-limit check and a late chunk. The previous
    // 32 frames must be ramped, with the remaining voice held silent.
    uint32_t start=0xfffff000u;
    simulated_cost=start+95999u;
    trial_sample(&slots[current],0,32,start,pcm);assert(!filter_trip);
    for(int j=0;j<512;j++)pcm[j]=3200;
    profile_record(0xfffffff0u,24,84);
    simulated_cost=start+96000u;
    assert(!trial_sample(&slots[current],0,40,start,pcm) && filter_trip);
    assert(filter_trip==41 && trip_share==40 && trip_note==55);
    page_to(FILTER);screen(1);
    write_ppm_as("build/host/limit-injected.ppm");
    assert(pcm[14]==3200 && pcm[16]==3100 && pcm[78]==0);
    simulated_cost=0;render();silent();
    clear_all();render();silent();assert(filter_trip);
    mode(0);render();assert(!filter_trip && !classic_running);
    play(64,100);for(int i=0;i<10;i++)render();
    assert(!quiet() && voice.vca);
    clear_all();render();silent();
    mode(1);render();assert(classic_running && !filter_trip);
    puts("PASS 64770 tracked and Duo controls, Hz labels, dry mode, held-note refusal, timer wrap, load trip, mute, panic and recovery");
    enum {N=4096};
    uint64_t times[N];
    uint32_t checksum=0;peak=0;
    for(int i=0;i<N;i++){
        pair.shape[0]=(i/9)%35;pair.shape[1]=(i/15)%35;
        pair.op=(i/35)%14;pair.balance=i%128;pair.subshape=(i/48)%11;
        pair.noise=127;pair.sub=127;pair.mask=i%16;
        pair.trim=(i/57)%181;pair.range2=(i%97)-48;
        mono.patch.range=48-i%97;pair.second=(7*i)%128;
        mono.patch.timbre=(5*i)%128;
        filter_patch.cut=(i*17)%255;filter_patch.res=i&63;
        if(i%13==0){play(1+i%127,127);click_on=1;app_tick(0,0);}
        if(i%149==148)clear_all();
        uint64_t t=stamp();render();times[i]=stamp()-t;
        for(int j=0;j<512;j+=2)checksum=checksum*65599u+(uint32_t)pcm[j];
        for(int j=0;j<4;j++)assert(abs(board.pole[j])<=8*FQ);
        assert(!filter_trip);
    }
    assert(peak>4000);
    qsort(times,N,sizeof *times,order);
    printf("PASS %d callbacks peak %u hash %08x\n",N,peak,checksum);
    printf("Host only, ns incl. publish and output checks, median %llu p99 %llu max %llu\n",
            (unsigned long long)times[N/2],(unsigned long long)times[4055],(unsigned long long)times[N-1]);
    clear_all();render();silent();
    assert(!board.excited);
    simulated_cost=96000u;
    assert(!trial_sample(&slots[current],0,0,0,pcm));
    assert(filter_trip==1 && trip_share==101 && !trip_note);
    page_to(FILTER);screen(1);
    write_ppm_as("build/host/limit-before-probe.ppm");
    simulated_cost=0;
    mode(0);render();silent();assert(!filter_trip);
    mode(1);play(61,100);render();
    assert(board.excited && first_note==61);
    stop(61);
    for(int i=0;i<128;++i)render();
    assert(!voice.vca && first_note==61 && board.excited);
    play(62,100);render();assert(first_note==61);
    clear_all();render();assert(!first_note && !board.excited);
    puts("PASS residual mixer isolation, simultaneous enable and gate, tail, retrigger, panic");
    puts("PASS 256 dry-input Classic callbacks, first excitation, wraparound FIR share, no-data trip at frame zero and Dry recovery");
}
