/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void turn(unsigned k,int delta){host_enc[k]=delta;controls(0);}
static void press(unsigned k){controls(1u<<k);}
static int render(FILE *out){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);
    int peak=0;
    for(int j=0;j<512;j+=2){
        assert(pcm[j]==pcm[j+1] && abs(pcm[j])<=20480);
        if(peak<abs(pcm[j]))peak=abs(pcm[j]);
        int16_t v=pcm[j];
        if(out)assert(fwrite(&v,2,1,out)==1);
    }
    fm1_ms+=6;
    return peak;
}
static void panel(void){
    press(BTN_FX);
    FxPatch *p=&pair.motion.fx;
    assert(nav.page==FX && p->program==FX_DIST && !p->on && p->x==64 && !p->y && !sound_dirty);
    for(int i=1;i<=FX_PITCH;i++){
        turn(ENC_KNOB1,i>1);
        assert(p->program==i && !p->on);
        turn(ENC_KNOB2,127);turn(ENC_KNOB3,127);
        assert(p->x==127 && p->y==63 && sound_dirty);
        const char *names[4],*values[4];char buf[4][6];
        fx_strip(names,values,buf);
        for(int j=0;j<4;j++)assert(text_w(&FONT_S,names[j])<=58 && text_w(&FONT_S,values[j])<=58);
        assert(text_w(&FONT_S,fx_labels[i].name)<=232 && text_w(&FONT_S,fx_labels[i].detail)<=232);
        turn(ENC_KNOB2,-127);turn(ENC_KNOB3,-127);
        assert(!p->x && !p->y);
    }
    turn(ENC_KNOB1,8);assert(p->program==FX_PITCH);
    turn(ENC_KNOB4,1);press(BTN_HOME);press(BTN_FX);
    assert(p->on && !dirty && !pattern_dirty && !clk_run);
    turn(ENC_KNOB1,-1);turn(ENC_KNOB3,1);assert(p->y==63);
    turn(ENC_KNOB3,-1);assert(!p->y);
    turn(ENC_KNOB2,64);
    page_to(MATRIX);turn(ENC_KNOB3,8);assert(pair.motion.mod[0].destination==12);
    turn(ENC_KNOB3,1);assert(pair.motion.mod[0].destination==13);
    puts("PASS FX page, four labeled controls, matrix destinations, navigation, boundaries and independent dirty state");
}
static void storage(void){
    Library b={0};b.magic=0x35464d53u;b.schema=3;b.generation=50;
    capture(&b.patch[0],&mono.patch,&pair,&filter_patch,(Label){"OLD"});
    b.patch[0].route[0].destination=4;
    b.song[1]=(Song){{"PATTERN"},pattern};
    b.pitch[1].play=1;b.pitch[1].type=1;b.pitch[1].ready=1;b.pitch[1].cv[5]=67482;
    uint32_t crc=bank_crc_n(&b,2916);memcpy((uint8_t*)&b+2916,&crc,4);
    assert(!blob_save(0,&b,2920));
    scan_library();assert(bank.generation==50 && !bank.fx[0].on && bank.fx[0].x==64);
    assert(bank.pitch[1].play==1 && bank.pitch[1].cv[5]==67482);
    fm1_ms+=1000;
#ifdef SWARA_F12
    assert(save_entry(0,8,(Label){"LOOP"},0)==1);
    factory_sound(0);assert(!pair.motion.fx.on);
    scan_library();assert(bank.generation==50 && pages_index[1].generation==1 && !memcmp(&b.pitch[1],&bank.pitch[1],sizeof(PitchLane)));
#else
    assert(write_record(0,8,(Label){"LOOP"})==1);
    factory_sound(0);assert(!pair.motion.fx.on);
    scan_library();assert(bank.generation==51 && !memcmp(&b.pitch[1],&bank.pitch[1],sizeof(PitchLane)));
#endif
    kind=0;browse[0]=SOUND_ROM+8;page_to(LOAD);press(BTN_SEL);
    assert(pair.motion.fx.program==FX_LOOP && pair.motion.fx.x==64 && pair.motion.fx.on);
    assert(pair.motion.mod[0].destination==13);
    for(int i=0;i<5;i++){
        b=bank;
#ifdef SWARA_F12
        SoundImage x;assert(read_entry(0,8,&x));b.patch[8]=x.patch;b.fx[8]=x.fx;
#endif
        ((uint8_t*)&b.fx[8])[i%4]=(uint8_t[]){17,128,64,2,0}[i];
        b.checksum=bank_crc(&b);assert(!bank_valid(&b));
    }
    puts("PASS F07 bank migration retains pitch and play mode, schema 4 recall, malformed FX values rejected");
}
static void loop(void){
    press(BTN_FX);turn(ENC_KNOB3,1);
    assert(!render(NULL));assert(!render(NULL));
    assert(loop_status==LOOP_EMPTY && !fx.unit.recorded);
    turn(ENC_KNOB3,-1);
    play(53,110);for(int i=0;i<75;i++)render(NULL);stop(53);
    assert(fx.unit.recorded && loop_status==LOOP_WRITING);
    turn(ENC_KNOB3,1);int peak=0;
    for(int i=0;i<120;i++)peak|=render(NULL);
    assert(loop_status==LOOP_PLAYING && peak>100 && !save_idle());
    clear_all();assert(!render(NULL));assert(!render(NULL));
    assert(loop_status==LOOP_HELD && fx.unit.recorded && fx.unit.hold);
    // A replay-side CV edit resumes the held loop without retriggering.
    pair.motion.fx.y=47;
    int resumed=0;
    for(int i=0;i<60;i++)resumed|=render(NULL);
    assert(loop_status==LOOP_PLAYING && resumed>100);
    turn(ENC_KNOB3,-1);render(NULL);assert(!fx.unit.hold);
    turn(ENC_KNOB3,1);render(NULL);assert(fx.unit.recorded);
#ifdef SWARA_F12
    assert(load_sound(SOUND_ROM+8,0)==5);
#else
    recall(&bank.patch[8]);pair.motion.fx=bank.fx[8];
#endif
    turn(ENC_KNOB3,1);
    render(NULL);assert(!render(NULL));assert(loop_status==LOOP_EMPTY && !fx.unit.recorded);
    puts("PASS empty loop mute, capture and replay, panic hold, resume, same-program recall clears transient audio");
}
static void fades(void){
    clear_all();factory_sound(0);assert(!render(NULL));
    pair.motion.fx=(FxPatch){FX_CRUSH,32,63,1};
    SwVoice v=SW_INIT;
    v.gate=1;v.fx1=64;v.fx2=252;
    for(int j=0;j<240;j++){
        if(j%40==0)fx_boundary(&pair.motion,&v);
        int a=fx_native(0,0);
        assert(a==0 && fx.gain==(j<120?119-j:j-119));
    }
    assert(fx.unit.program==FX_CRUSH && fx.gain==120 && !fx.step);
    fx.dc=-3072*16384;
    pair.motion.fx.on=0;
    for(int j=0;j<120;j++){
        if(j%40==0)fx_boundary(&pair.motion,&v);
        assert(fx_output(fx_native(0,0))==3072*(119-j)/120);
    }
    fx_boundary(&pair.motion,&v);
    assert(!fx_output(fx_native(0,0)) && !fx.dc);
    clear_all();assert(!render(NULL));
    clk_ext_quarter=22050;publish();assert(slots[current].pair.motion.fx_tempo==120);
    clk_ext_quarter=8820;publish();assert(slots[current].pair.motion.fx_tempo==240);
    clk_ext_quarter=0;
    puts("PASS native 120-frame fade both sides, zero-bias switch and external tempo admission");
}
static void stress(void){
    press(BTN_FX);play(60,102);
    for(int i=0;i<1024;i++){
        pair.motion.fx=(FxPatch){1+i%16,(i*17)&127,(i*11)&63,(i>>3)&1};
        clk_tempo=40+i%201;
        render(NULL);
        assert(!filter_trip && fx.gain>=0 && fx.gain<=120);
    }
    int32_t buf[512]={0};
    pair.motion.fx.on=1;publish();
    simulated_cost=96000;
    assert(!trial_sample(&slots[current],0,0,0,buf) && filter_trip);
    simulated_cost=0;assert(!render(NULL));
    stop(60);turn(ENC_KNOB4,-1);assert(!render(NULL) && !filter_trip);
    puts("PASS 1024 rapid changes, bounded output, 4 ms Dry FX mute and recovery");
}
static void tour(FILE *file){
    int x[]={64,80,40,65,58,50,48,36,47,45,43,83,70,80,85,76,88};
    int y[]={0,35,34,40,39,50,58,55,49,57,51,58,58,55,55,0,49};
    factory_sound(0);filter_patch.on=1;clk_tempo=120;
    press(BTN_FX);
    for(int i=0;i<=FX_PITCH;i++){
        clear_all();assert(!render(NULL));
        turn(ENC_KNOB1,(i?i:1)-pair.motion.fx.program);
        turn(ENC_KNOB2,x[i]-pair.motion.fx.x);turn(ENC_KNOB3,y[i]-pair.motion.fx.y);
        turn(ENC_KNOB4,i?1:-1);
        int peak=0,tail=0;
        for(int j=0;j<384;j++){
            if(j==6)play(53,110);
            if(j==52)stop(53);
            if(j==76)play(60,112);
            if(j==138)stop(60);
            if(j==136 && i==FX_LOOP)turn(ENC_KNOB3,1);
            if(j==204 && i==FX_LOOP)turn(ENC_KNOB2,-18);
            if(j==335)turn(ENC_KNOB4,-1);
            int k=render(file);
            if(j>=3 && j<335)assert(fx.unit.program==i);
            if(j>190 && j<335 && k>tail)tail=k;
            if(k>peak)peak=k;
            assert(!filter_trip);
        }
        assert(peak>100 && !fx.unit.program && !fx.step);
        if(i==FX_LOOP || i==FX_DUB || i==FX_3_16)assert(tail>100);
        printf("FX %02d x %d y %d peak %d tail %d\n",i,x[i],y[i],peak,tail);
    }
    puts("PASS live Classic host render of bypass and all 16 programs, transitions, tails and stereo bounds");
}
int main(int argc,char **argv){
    assert(argc==2);apply();scan_library();panel();storage();loop();fades();stress();
    FILE *f=fopen(argv[1],"wb");assert(f);tour(f);assert(!fclose(f));
}
