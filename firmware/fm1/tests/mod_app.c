/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#include "filter_control.h"
#undef main
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t pcm[512];
static unsigned peak,hash;
static void render(void){
    publish();
    memset(pcm,0,sizeof pcm);
    app_audio(pcm,256);
    for(int j=0;j<512;j+=2){
        assert(pcm[j]==pcm[j+1] && pcm[j]>-29491 && pcm[j]<29491);
        unsigned a=abs(pcm[j]);
        if(a>peak)peak=a;
        hash=hash*65599u+(unsigned)pcm[j];
    }
}
static void silent(void){for(int j=0;j<512;j++)assert(!pcm[j]);}
static void midi(int src,int st,int a,int b){
    uint8_t *msg=mq[mq_w++%64];
    msg[0]=st;msg[1]=a;msg[2]=b;msg[3]=src;
    midi_poll(0);
}
static void edit(int page,int knob,int delta){
    page_to(page);host_enc[knob]=delta;controls(0);
}
static void panel(void){
#ifdef SWARA_F12_RC
    setup_boot();
#endif
    char timing[24]="ISR max ";
    format_peak(timing,3715u*24u);
    assert(!strcmp(timing,"ISR max 3715 us 63%"));
    const char *names[4],*values[4];char buf[4][6];
    for(int i=0;i<12;i++){
        edit(MATRIX,ENC_SELECT,i?1:0);
        assert(slot==i);
        edit(MATRIX,ENC_KNOB4,-127);assert(pair.motion.mod[slot].amount==-63);
        edit(MATRIX,ENC_KNOB4,127);assert(pair.motion.mod[slot].amount==63);
        edit(MATRIX,ENC_KNOB2,-100);edit(MATRIX,ENC_KNOB3,-100);
        for(int j=0;j<26;j++){
            motion_strip(MATRIX,names,values,buf);
            for(int k=0;k<4;k++)assert(values[k] && text_w(&FONT_S,values[k])<=58);
            edit(MATRIX,ENC_KNOB2,1);edit(MATRIX,ENC_KNOB3,1);
        }
        assert(pair.motion.mod[slot].source==31 && pair.motion.mod[slot].destination==26);
    }
    edit(MATRIX,ENC_KNOB1,-127);assert(slot==0);
    for(int i=0;i<4;i++){
        edit(ENV1,ENC_KNOB1+i,127);assert(pair.motion.env1[i]==127);
        edit(ENV2,ENC_KNOB1+i,-127);
    }
    assert(!(mono.patch.attack || mono.patch.decay || mono.patch.sustain || mono.patch.release));
    for(int i=0;i<2;++i){
        ModLfo *l=&pair.motion.lfo[i];
        edit(LFO1+i,ENC_KNOB1,127);edit(LFO1+i,ENC_KNOB4,12);
        assert(l->wave==20 && l->mode==3);
        edit(TIMING,ENC_KNOB1+2*i,1);edit(TIMING,ENC_KNOB2+2*i,3);
        assert(l->sync && l->division==6);
        edit(LFO1+i,ENC_KNOB2,-2);assert(l->division==4);
        edit(LFO1+i,ENC_KNOB3,123);assert(l->attack==123);
    }
    edit(MODE_PAGE,MODE_ENCODER,1);edit(FILTER,ENC_KNOB4,110);edit(HOME,ENC_KNOB3,10);
    assert(filter_patch.on && pair.motion.depth_env==10 && pair.motion.depth_lfo==63);
#ifdef SWARA_F12_RC
    assert(cfg.tempo==120 && dirty && !prefs_writes);
    edit(MODE_PAGE,MODE_ENCODER,-1);
    assert(!dirty && !prefs_writes);
#else
    assert(cfg.tempo==120 && !dirty);
    edit(MODE_PAGE,MODE_ENCODER,-1);
#endif
    mono.patch=(SwControls)SW_DEFAULTS;pair=(DualPatch)DUAL_INIT;
    puts("PASS Amber slot travel, source and destination labels, 2 ADSRs, 2 LFOs, sync divisions, filter, HOME and setup isolation");
}
static void performance(void){
    assert(!mod_routing(&pair.motion));
    pair.motion.mod[11].amount=-63;
    assert(mod_routing(&pair.motion)==ROUTED_WHEEL);
    pair.motion.mod[10].amount=32;
    assert(mod_routing(&pair.motion)==(ROUTED_WHEEL|ROUTED_BEND));
    pair.motion.mod[11].amount=0;
    pair.motion.mod[10].amount=0;
    pair.motion.mod[0]=(Route){-2,6,26};
    publish();
    assert(slots[current].pair.motion.routed==(ROUTED_WHEEL|ROUTED_ADSR));
    pair.motion.mod[0].amount=0;
    assert(slots[current].pair.motion.mod[0].amount==-2);
    pair=(DualPatch)DUAL_INIT;
    midi_ch=1;
    midi(1,0xd1,50,0);assert(!pair.motion.pressure);
    midi(1,0xd0,19,0);midi(2,0xb0,16,5);midi(1,0xb0,17,6);
    midi(2,0xb0,2,7);midi(1,0xb0,4,8);midi(1,0xb0,1,77);midi(2,0xe0,127,127);
    midi(1,0x90,53,99);midi(2,0x90,67,80);render();
    const ModPatch *b=&slots[current].pair.motion;
    assert(b->pressure==38 && b->wheel==154 && b->bend==255);
    for(int i=0;i<4;i++)assert(b->cc[i]==10+2*i);
    assert(mono.patch.note==67);
    midi(2,0xb0,64,127);midi(2,0x80,67,0);render();assert(mono.patch.note==67);
    midi(2,0xb0,64,0);render();assert(mono.patch.note==53 && mono.patch.velocity==99);
    midi(1,0x80,53,0);midi(1,0xb0,1,0);midi(2,0xe0,0,64);
    clear_all();render();silent();
    pair=(DualPatch)DUAL_INIT;
    pair.motion.mod[8].amount=pair.motion.mod[9].amount=0;
    pair.motion.lfo[1]=(ModLfo){0,127,0,2,0,3};
    pair.motion.mod[0]=(Route){63,0,18};
    for(int i=0;i<50;i++){render();silent();}
    play(55,120);render();assert(voice.vca==255);
    stop(55);
    for(int i=0;i<160;i++)render();
    assert(voice.stage==SW_DEAD && !voice.vca && quiet());silent();
    play(55,80);render();clear_all();render();silent();
    puts("PASS USB/TRS CC and channel pressure, bend, sustain priority, panic and post-release silence with VCA rows removed");
}
static void stress(void){
    pair=(DualPatch)DUAL_INIT;mono.patch=(SwControls)SW_DEFAULTS;
    edit(MODE_PAGE,MODE_ENCODER,1);
    unsigned start=0x9e3779b9u;
    peak=hash=0;
    for(int i=0;i<4096;i++){
        ModPatch *m=&pair.motion;
        pair.shape[0]=(i/9)%35;pair.shape[1]=(i/15)%35;
        pair.op=(i/35)%14;pair.balance=i%128;pair.subshape=(i/48)%11;
        pair.noise=127;pair.sub=127;pair.mask=i%16;
        pair.trim=(i/57)%181;pair.range2=(i%97)-48;
        mono.patch.range=48-i%97;pair.second=(7*i)%128;
        mono.patch.timbre=(5*i)%128;
        m->depth_env=i&63;m->depth_lfo=63-(i&63);
        for(int j=0;j<12;j++){
            start=start*1664525u+1013904223u;
            m->mod[j]=(Route){(int8_t)((int)(start%126)-63),(start>>19)%32,(start>>8)%27};
        }
        for(int j=0;j<2;j++)m->lfo[j]=(ModLfo){(i+8*j)%21,i%128,i%128,(i+j)%4,(i>>7)&1,(i/13)%8};
        midi_mod=(i*17)&127;
        filter_patch.cut=(i*17)%255;filter_patch.res=i&63;
        if(i%13==0){play(1+i%127,127);click_on=1;app_tick(0,0);}
        if(i%149==148)clear_all();
        render();
        for(int j=0;j<4;j++)assert(abs(board.pole[j])<=8*FQ);
    }
    assert(peak>4000 && classic_running && !filter_trip);
    printf("PASS 4096 Classic callbacks with changing routes, pitch, resonance and clock. Peak %u, hash %08x\n",peak,hash);
    simulated_cost=96000;
    assert(!trial_sample(&slots[current],0,0,0,pcm) && filter_trip);
    simulated_cost=0;click_on=0;clear_all();render();silent();
    edit(MODE_PAGE,MODE_ENCODER,-1);render();silent();assert(!filter_trip && !classic_running);
}
static void audition(FILE *f,int classic,int routes){
    pair=(DualPatch)DUAL_INIT;mono.patch=(SwControls)SW_DEFAULTS;
    clear_all();midi_mod=0;mk_bend_sm=0;click_on=0;
    filter_patch=(FilterPatch){classic,98,10};
    pair.shape[0]=2;pair.balance=40;pair.shape[1]=1;pair.detune=6;
    mono.patch.timbre=35;
    ModPatch *m=&pair.motion;
    m->lfo[0]=(ModLfo){0,80,0,1,0,3};
    m->lfo[1]=(ModLfo){3,76,0,1,1,2};
    m->env1[0]=12;
    if(routes){
        m->mod[0]=(Route){19,0,2};
        m->mod[1]=(Route){15,19,8};
        m->mod[2]=(Route){8,1,7};
        m->depth_env=36;m->depth_lfo=7;
    }
    for(int i=0;i<690;i++){
        if(i==8 || i==173 || i==338 || i==503)play((int[]){53,60,56,65}[i/165],100);
        if(i==128 || i==293 || i==458 || i==623)stop(mono.patch.note);
        render();
        for(int j=0;j<512;j+=2){
            int16_t y=(int16_t)pcm[j];
            assert(fwrite(&y,sizeof y,1,f)==1);
        }
    }
}
int main(int argc,char **argv){
    assert(argc==2);panel();performance();stress();
    FILE *f=fopen(argv[1],"wb");assert(f);
    for(int classic=0;classic<2;classic++)for(int routes=0;routes<2;routes++)audition(f,classic,routes);
    assert(fclose(f)==0);
}
