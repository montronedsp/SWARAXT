/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
static void interrupt_worker(unsigned frame);
#define CLOUD_TEST_INTERRUPT(i) interrupt_worker(i)
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include "board_modes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void press(unsigned k){controls(1u<<k);}
static void turn(unsigned k,int delta){host_enc[k]=delta;controls(0);}
static int samples[512];
static unsigned inject_at=256,inject_mode;
static int interrupted[512];
static void interrupt_worker(unsigned frame){
    if(frame!=inject_at)return;
    inject_at=256;
    if(inject_mode==1){simulated_cost+=96000u;return;}
    if(inject_mode==2){simulated_cost+=8400u;return;}
    if(inject_mode==3){clear_all();publish();}
    memset(interrupted,0,sizeof interrupted);
    app_audio(interrupted,256);
}
static int render(void){
    memset(samples,0,sizeof samples);
    publish();app_audio(samples,256);
    cloud_service();
    assert(cloud_done==cloud_posted);
    int peak=0;
    for(int j=0;j<512;j++){
        assert(abs(samples[j])<32768);
        if(peak<abs(samples[j]))peak=abs(samples[j]);
    }
    fm1_ms+=6;
    assert(!filter_trip && !cloud_trip);
    return peak;
}
static void panel(void){
    FxPatch f=pair.motion.fx;
    assert(!space.on && !cloud_busy);
    press(BTN_FX);turn(ENC_SELECT,1);
    assert(space_page && nav.page==FX);
    const char *names[4],*values[4];char buf[4][6];
    for(int j=0;j<4;j++)turn(ENC_KNOB1+j,127);
    space_strip(names,values,buf);
    for(int j=0;j<4;j++)assert(text_w(&FONT_S,names[j])<=58 && text_w(&FONT_S,values[j])<=58);
    assert(space.mix==127 && space.decay==127 && space.damp==127 && space.on);
#ifdef SWARA_F12_RC
    assert(sound_dirty);
#else
    assert(!sound_dirty);
#endif
    assert(!dirty && !pattern_dirty && !memcmp(&f,&pair.motion.fx,sizeof f));
    assert(space.on==1 && !strcmp(values[3],"On"));
    assert(text_w(&FONT_S,"Fine  /  44.1 kHz")<=240);
    assert(!render() && cloud_busy && !save_idle());
    assert(cloud_bus.core.age==256 && cloud_bus.core.cursor==CLOUD_WORDS-256);
    turn(ENC_KNOB4,1);assert(!render() && space.on==1 && cloud_bus.core.age==512);
    for(int j=0;j<4;j++)turn(ENC_KNOB1+j,-127);
    assert(!space.mix && !space.decay && !space.damp && !space.on);
    assert(!render() && !cloud_busy);
    turn(ENC_SELECT,-1);assert(!space_page);
    turn(ENC_SELECT,1);press(BTN_FX);assert(!space_page && nav.page==FX);
    assert(!memcmp(&f,&pair.motion.fx,sizeof f));
    puts("PASS Amber controls and independent FX, default OFF, ramps, write interlock");
}
static void guards(void){
    factory_sound(0);filter_patch.on=0;
    space=(CloudPatch){127,127,0,1};
    play(53,110);
    for(int i=0;i<80;i++)render();
    stop(53);
    assert(cloud_busy);
    clear_all();assert(!render() && !cloud_busy);
    for(int i=0;i<160;i++)assert(!render());
    play(61,110);for(int i=0;i<80;i++)render();
    stop(61);factory_sound(0);
    assert(!space.on);render();assert(!cloud_busy);
    // F08 is the authority for mono and for existing settings.
    for(int j=222;j<256;j++)assert(samples[2*j]==samples[2*j+1]);
    space.on=1;render();
    simulated_cost=96000;
    cloud_render(samples,space,0);
    assert(cloud_trip==WET_ISR && !cloud_busy && !cloud_admit(space,0));
    simulated_cost=0;space.on=0;assert(!cloud_admit(space,0) && !cloud_trip);
    clear_all();assert(!render());
    puts("PASS Panic, stale-tail refusal, sound recall fades to bypass, injected 4 ms wet limit and rearm");
}
static void first_post(void){
    // No earlier tank job is required for a wet ISR fault. The board
    // stays live and no new work is published until K4 goes Off.
    factory_sound(0);filter_patch.on=1;
    pair.motion.fx=(FxPatch){FX_DUB,47,35,1};
    TEST_BOARD_MODE(1);
    for(int i=0;i<4;i++)render();
    assert(TEST_FINE_ACTIVE && fx.unit.program==FX_DUB && !cloud_busy);
    play(53,110);
    for(int i=0;i<16;i++)render();
    assert(render()>100);
    space.on=1;
    unsigned id=cloud_posted;
    uint32_t start=UINT32_MAX-400;
    simulated_cost=start+96000u;
    int32_t copy[512];memcpy(copy,samples,sizeof copy);
    cloud_render(samples,space,start);
    assert(cloud_trip==WET_ISR && cloud_trip_ticks==96000u);
    assert(!cloud_busy && !cloud_admit(space,0) && cloud_posted==id);
    assert(!memcmp(copy,samples,sizeof copy) && !filter_trip);
    char line[24];
    space_fault(line,cloud_trip,cloud_trip_ticks);
    assert(!strcmp(line,"Wet ISR 4000 us 68%"));
    for(int i=WET_ISR;i<=WET_WORK;i++){
        space_fault(line,i,139320u);
        assert(text_w(&FONT_S,line)<=240);
        space_fault(line,i,UINT32_MAX);
        assert(text_w(&FONT_S,line)<=240);
    }
    space.on=0;
    assert(!cloud_admit(space,0) && !cloud_trip && !cloud_trip_ticks);
    space.on=1;simulated_cost=start+95999u;
    cloud_render(samples,space,start);
    assert(cloud_busy && cloud_posted==id+1 && !cloud_trip);
    simulated_cost+=30000;
    cloud_service();
    assert(cloud_span==125999 && cloud_job.cost==0 && cloud_job.valid);
    simulated_cost=0;space.on=0;render();
    stop(53);clear_all();factory_sound(0);render();
    puts("PASS active Fine board, first post wrap at 95999/96000 ticks, trip time, display widths, dry continuity and Off rearm");
}
static void scheduling(void){
    assert(!cloud_busy && !cloud_trip && cloud_done==cloud_posted);
    // On the old combined clock 3.8 ms + 0.35 ms crossed 4 ms.
    // These are synthetic ticks, deliberately not a timing prediction.
    cloud_posted=cloud_done=UINT32_MAX;
    simulated_cost=91200;
    space.on=1;publish();
    memset(samples,0,sizeof samples);
    cloud_input[1][10]=12000;
    cloud_render(samples,space,0);
    assert(cloud_busy && cloud_posted==0 && !cloud_trip);
    inject_at=72;inject_mode=2;
    cloud_service();
    assert(cloud_job.valid && cloud_done==0 && cloud_peak==8400);
    assert(cloud_bus.core.age==256);
    simulated_cost=91200;
    cloud_render(samples,space,0);
    assert(!cloud_trip && cloud_posted==1);
    // Expire the worker in flight, across a free-running timer wrap.
    simulated_cost=UINT32_MAX-400;
    inject_at=104;inject_mode=1;
    cloud_service();
    assert(!cloud_job.valid && cloud_done==1 && cloud_peak==96000);
    simulated_cost=0;
    cloud_render(samples,space,0);
    assert(cloud_trip==WET_WORK && cloud_trip_ticks==96000 && !cloud_busy);
    space.on=0;render();
    // Interrupt the real worker at each guard boundary plus the last
    // sample. Poison pending output. No incomplete frame may escape.
    for(unsigned k=0;k<=32;k++){
        space.on=1;publish();
        memset(samples,0,sizeof samples);
        app_audio(samples,256);
        assert(cloud_busy && cloud_job.reset && cloud_posted!=cloud_done);
        memset(cloud_job.wet,0x55,sizeof cloud_job.wet);
        simulated_cost+=38000u;
        inject_at=k<32?k*8:255;inject_mode=0;
        cloud_service();
        assert(cloud_trip==WET_LATE && cloud_trip_ticks==38000u && !cloud_busy && cloud_posted==cloud_done);
        for(unsigned j=0;j<512;j++)assert(interrupted[j]==0);
        space.on=0;render();
    }
    space.on=1;publish();app_audio(samples,256);
    inject_at=113;inject_mode=3;cloud_service();
    assert(!cloud_busy && !cloud_trip && cloud_done==cloud_posted);
    for(unsigned j=0;j<512;j++)assert(interrupted[j]==0);
    space.on=1;
    for(int j=0;j<64;j++)assert(!render());
    // No work is executed twice, including service during a display wait.
    NativeCloud b=cloud_bus;idle_ok=1;app_idle();idle_ok=0;
    assert(!memcmp(&b,&cloud_bus,sizeof b));
    space.on=0;render();
    puts("PASS separate clocks, native clock, wrap, partial deadline, 33 late IRQ boundaries, panic and stale return exclusion");
}
static void resonance(void){
    // Identical control stream through Classic at every panel resonance.
    factory_sound(0);
    filter_patch.on=1;
    space=(CloudPatch){84,127,67,1};
    play(53,110);
    // The undelayed AP products agree. Allow the first unequal tank
    // taps (> 51 ms) and the scheduled return to emerge before testing side.
    for(int i=0;i<16;i++)render();
    page_to(FILTER);turn(ENC_KNOB2,-63);
    for(int r=0;r<=63;r++){
        if(r)turn(ENC_KNOB2,1);
        assert(filter_patch.res==r);
        int cutoff=96+(r*7)%150;
        turn(ENC_KNOB1,cutoff-filter_patch.cut);
        assert(filter_patch.cut==cutoff);
        int side=0;
        for(int i=0;i<8;i++){
            render();
            for(int j=0;j<256;j++)side|=samples[2*j]-samples[2*j+1];
        }
        if(!side)fprintf(stderr,"No stereo at resonance %d, actual %d\n",r,board.resonance);
        assert(side && cloud_busy && !cloud_trip && board.resonance>=0);
    }
    // Lose a block with a real tail. The next interrupt may only use
    // the previous offset for 64 samples, then the live dry signal.
    memset(samples,0,sizeof samples);
    app_audio(samples,256);
    CloudStereo last=cloud_last;
    assert(last.l || last.r);
    unsigned id=cloud_posted;
    inject_at=163;inject_mode=0;
    cloud_service();
    assert(cloud_trip==WET_LATE && !filter_trip && !cloud_busy);
    for(unsigned j=0;j<256;j++){
        int gain=j<64?63-(int)j:0;
        int x=cloud_input[id&1][j];
        assert(interrupted[2*j]==cloud_bound(x+(last.l*gain>>6),24575));
        assert(interrupted[2*j+1]==cloud_bound(x+(last.r*gain>>6),24575));
    }
    stop(53);space.on=0;render();clear_all();render();
    page_to(HOME);
    puts("PASS N53 Classic cutoff sweep with all 64 resonance values, max decay, stereo wet activity, mid-tail late return fade");
}
static void stress(int fine){
    TEST_BOARD_MODE(fine);
    filter_patch.on=1;
    space=(CloudPatch){127,127,0,1};
    for(int i=1;i<=16;i++){
        pair.motion.fx=(FxPatch){i,48,42,1};
        play(50+i,102);
        int side=0;
        for(int j=0;j<96;j++){
            if(j==52)stop(50+i);
            if(i==FX_LOOP && j==36)pair.motion.fx.y=63;
            if(i==FX_LOOP && j==0)pair.motion.fx.y=0;
            render();
            for(int k=0;k<256;k++)side|=samples[k*2]-samples[k*2+1];
        }
        assert(fx.unit.program==i && side && TEST_FINE_ACTIVE==fine);
    }
    press(BTN_PLAY);
    for(int j=0;j<1024;j++){
        space=(CloudPatch){(j*13)&127,(j*51)&127,(j*105)&127,j%7!=2};
        if(j==384){arp_enabled=1;play(48,103);play(60,102);}
        if(j==768){stop(60);stop(48);arp_enabled=0;}
        midi_mod=j&127;render();
    }
    press(BTN_PLAY);
    clear_all();space.on=0;
#ifndef SWARA_F12_LIVE
    TEST_BOARD_MODE(0);
#endif
    render();
    assert(!cloud_busy && !host_blob[0][0] && !host_blob[1][0]);
    puts("PASS Classic, all sixteen live effects, 1024 rapid edits, transport, arp and MIDI modulation");
}
static void board_panel(void){
    clear_all();factory_sound(0);filter_patch.on=0;render();
    press(BTN_FX);
    turn(ENC_KNOB1,FX_LOOP-pair.motion.fx.program);
    turn(ENC_KNOB3,-127);
    const char *names[4],*values[4];char buf[4][6];
#ifdef SWARA_F12_LIVE
    const char *modes[]={"Off","Fine","Fine"};
#else
    const char *modes[]={"Off","Orig","Fine"};
#endif
    for(int i=0;i<3;i++){
        turn(ENC_KNOB4,i?1:-127);fx_strip(names,values,buf);
        assert(!strcmp(values[3],modes[i]) && text_w(&FONT_S,values[3])<=58);
        assert(pair.motion.fx.on==(i!=0));
#ifndef SWARA_F12_LIVE
        assert(TEST_FINE_SELECTED==(i==2));
#endif
        render();render();
        assert(TEST_FINE_ACTIVE==TEST_FINE_SELECTED && !cloud_busy);
    }
#ifndef SWARA_F12_LIVE
    assert(text_w(&FONT_S,"K4 Off / Orig / Fine")<=240);
#endif
    assert(text_w(&FONT_S,"44.1k / SELECT Rev")<=240);
    assert(text_w(&FONT_S,"K4 Fine / SELECT Rev")<=240);
    play(53,110);
    for(int i=0;i<92;i++)render();
    stop(53);turn(ENC_KNOB3,1);
    int peak=0;
    for(int i=0;i<100;i++)peak|=render();
    assert(peak>100 && loop_status==LOOP_PLAYING && !save_idle());
    clear_all();assert(!render() && fx.unit.hold && TEST_FINE_ACTIVE);
    assert(!render() && loop_status==LOOP_HELD);
    pair.motion.fx.y=47;
    peak=0;for(int i=0;i<80;i++)peak|=render();
    assert(peak>100 && !fx.unit.hold);
    turn(ENC_KNOB4,-1);render();render();
#ifdef SWARA_F12_LIVE
    assert(!pair.motion.fx.on && !fx.unit.program && loop_status==LOOP_NONE && !fx.unit.recorded);
#else
    assert(!TEST_FINE_ACTIVE && loop_status==LOOP_EMPTY && !fx.unit.recorded);
#endif
    turn(ENC_KNOB4,1);render();render();
    assert(TEST_FINE_ACTIVE && !fx.unit.recorded);
    // A prior input sample must never leak across the Fine handoff.
    fx.step=-1;fx.gain=1;
    assert(fx_native(7000000,6835)==0 && !fx.gain && fx.reset_pending);
    clear_all();factory_sound(0);render();
    assert(!TEST_FINE_SELECTED && !TEST_FINE_ACTIVE && !space.on && !pair.motion.fx.on);
    puts("PASS Fine panel, no stored format change, live loop hold/resume, handoff silence and clean recall");
}
static void demo(FILE *f,unsigned program,int wet,int board_mode){
    const Factory *p=&programs[program-1];
    recall(&p->sound);pair.motion.tone=p->tone;
    filter_patch.on=1;
    space=(CloudPatch){84,108,67,wet!=0};
    if(board_mode){
        unsigned effect=program==10?FX_DUB:program==3?FX_COMB_PLUS:program==5?FX_PITCH:
                        program==4?FX_RING:program==6?FX_FB:FX_16;
        pair.motion.fx=(FxPatch){effect,47,38,1};
        TEST_BOARD_MODE(board_mode==2);
    }
    int note=0,peak=0,side=0;
    const int bass[]={36,48,43,51,36,36,55,43,36,48,43,60,36,51,43,48};
    for(int j=0;j<2240;j++){
        if(j>=4 && j<644){
            int k=j-4;
            if(!(k%40)){
                note=bass[k/40]+(program==10?0:12);
                play(note,((k/40)%4)?96:119);
            }
            if(k%40==((k/40)%3?13:27))stop(note);
        }
        int a=render();if(a>peak)peak=a;
        if(j>=3 && board_mode)assert(fx.unit.program && TEST_FINE_ACTIVE==(board_mode==2));
        int16_t block[512];
        for(int i=0;i<512;i+=2){
            side|=samples[i]-samples[i+1];
            block[i]=samples[i];block[i+1]=samples[i+1];
        }
        assert(fwrite(block,sizeof block,1,f)==1);
    }
    assert(!!side==!!wet && peak>100);
    printf("PASS program %u %s wet %d peak %d\n",program,p->title,wet,peak);
}
int main(int argc,char **argv){
    apply();scan_library();
    if(argc==1){
        panel();guards();first_post();scheduling();resonance();
#ifndef SWARA_F12_LIVE
        stress(0);
#endif
        stress(1);board_panel();return 0;
    }
    assert(argc==4 || argc==5);
    FILE *f=fopen(argv[3],"wb");assert(f);
    demo(f,atoi(argv[1]),atoi(argv[2]),argc==5?atoi(argv[4]):0);
    assert(!fclose(f));
}
