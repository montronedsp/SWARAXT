// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// Build against 91430, 91431 and 91432. Compare complete signed stereo
// streams without normalizing, aligning, muting or discarding transitions.
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void button(unsigned b){controls(1u<<b);}
static void knob(unsigned k,int delta){host_enc[k]=delta;controls(0);}
static int ordinary(int p){return (p>=6 && p<=8) || (p>=11 && p<=14);}
static void block(FILE *out){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);seq_output();cloud_service();fm1_ms+=6;
    assert(!filter_trip && !cloud_trip && cloud_posted==cloud_done);
    for(int i=0;i<512;i++)assert(pcm[i]>=-32768 && pcm[i]<=32767);
    if(out)assert(fwrite(pcm,sizeof pcm,1,out)==1);
}
static void tour(FILE *out,int legacy){
    button(BTN_FX);
    pair.motion.fx=(FxPatch){FX_DELAY,64,42,0};
    if(legacy)button(BTN_SEL);
#ifdef SWARA_F12_MODES
    assert(delay_legacy==legacy);
#endif
    for(int p=1;p<=16;p++){
        filter_patch.on=1;filter_patch.res=52;
        pair.motion.fx=(FxPatch){p,127,52,1};
        space=(CloudPatch){83,127,30,1};
        for(int j=0;j<620;j++){
            if(j==6)play(48,102);
            if(j==89)stop(48);
            if(j==216)play(59,112);
            if(j==315)stop(59);
            if(j>=340 && j<435)pair.motion.fx.x=(11*j)&127;
            if(j==435)pair.motion.fx.x=0;
            if(j==492)pair.motion.fx.x=64;
            if(j==520)space.on=0;
            if(j==595)pair.motion.fx.on=0;
            block(out);
            if(j>=6 && j<595){
                assert(fx.unit.program==p);
#ifdef SWARA_F12_MODES
                assert(fx.unit.legacy==(legacy && ordinary(p)));
                if(fx.unit.legacy)assert(fx.unit.write<1280 && fx.unit.read<1280);
#endif
            }
        }
        assert(!fx.unit.program && !fx.step);
    }
    puts("PASS all 16 programs, Classic, Clouds, time edits, note release and bypass");
}

#ifdef SWARA_F12_MODES
static void display(const char *state){
    const char *names[4],*values[4];char buf[4][6];
    fx_strip(names,values,buf);
    assert(!strcmp(state,values[3]) && text_w(&FONT_S,values[3])<=58);
    static uint16_t pixels[240*240];
    screen(0);memcpy(pixels,fb,sizeof pixels);screen(1);
    assert(!memcmp(pixels,fb,sizeof pixels));
}
static void check_switches(void){
    button(BTN_FX);
    assert(!delay_legacy && !space_page);
    assert(text_w(&FONT_S,"HD / SEL for Legacy")<=232);
    assert(text_w(&FONT_S,"Legacy / SEL for HD")<=232);
    for(int p=1;p<=16;p++){
        pair.motion.fx=(FxPatch){p,119,46,0};
        unsigned edits=sound_dirty,revision=motion_edit;
        display("Off");button(BTN_SEL);
        assert(delay_legacy==ordinary(p));
        display("Off");button(BTN_SEL);
#ifdef SWARA_F12_RC
        assert(sound_dirty==(edits || ordinary(p)));
#else
        assert(sound_dirty==edits);
#endif
        assert(!delay_legacy && motion_edit==revision);
        knob(ENC_KNOB4,1);display(ordinary(p)?"HD":"Fine");
        if(p==6)write_ppm_as("build/host/HD.ppm");
        button(BTN_SEL);display(ordinary(p)?"LEG":"Fine");
        if(p==6)write_ppm_as("build/host/Legacy.ppm");
        knob(ENC_SELECT,1);assert(space_page);button(BTN_SEL);
        assert(delay_legacy==ordinary(p));
        knob(ENC_SELECT,-1);assert(!space_page);
        knob(ENC_KNOB4,-1);display("Off");
        assert(delay_legacy==ordinary(p));button(BTN_SEL);assert(!delay_legacy);
    }
    puts("PASS HD default, seven SEL choices, nine unaffected, retained bypass, Clouds navigation and incremental redraw");
    pair.motion.fx=(FxPatch){FX_DUB,95,52,1};
    button(BTN_SEL);fx_lock=1;factory_sound(0);
    assert(delay_legacy && pair.motion.fx.on && pair.motion.fx.program==FX_DUB);
    fx_lock=0;factory_sound(0);
    assert(delay_legacy && !pair.motion.fx.on);
    button(BTN_FX);pair.motion.fx=(FxPatch){FX_DELAY,64,48,1};
    button(BTN_SEL);assert(!delay_legacy);
    filter_patch.on=1;space=(CloudPatch){84,127,44,1};
    button(BTN_PLAY);
    for(int j=0;j<30;j++)block(NULL);
    assert(fx.unit.program==FX_DELAY && !fx.unit.legacy && fx.gain==FX_RAMP && clk_run);
    // A foreground edit after publication cannot change a block in flight.
    publish();button(BTN_SEL);
    int32_t a[512]={0};app_audio(a,256);cloud_service();
    assert(delay_legacy && !fx.unit.legacy && fx.gain==FX_RAMP);
    for(int k=0;k<200;k++){
        if(k)button(BTN_SEL);
        for(int j=0;j<4;j++)block(NULL);
        assert(fx.unit.legacy==delay_legacy && !fx.step && fx.gain==FX_RAMP && clk_run);
        if(k%11==0){button(BTN_SEL);block(NULL);button(BTN_SEL);for(int j=0;j<4;j++)block(NULL);}
        assert(fx.unit.legacy==delay_legacy && clk_run && !filter_trip && !cloud_trip);
    }
    button(BTN_PLAY);
    clear_all();space.on=0;
    for(int j=0;j<8;j++)block(NULL);
    assert(!test_writes);
    puts("PASS snapshot ownership, recall, FX LOCK, PLAY, 200 switches and rapid reversals, no storage writes");
    // Make a full dirty HD ring wrap. Both handoff directions must be
    // silent until new samples are written, including the first 1280 words.
    for(int p=6;p<=14;p++)if(ordinary(p)){
        for(int pass=0;pass<2;pass++){
            memset(fine_bus.line,0x33,sizeof fine_bus.line);
            delay_request=pass==0;
            fx_reset(&fx.unit,p);fine_start(p);
            fx_configure(&fx.unit,254,252,40);fine_configure(&fine_bus,&fx.unit);
            for(int i=0;i<2*DLY_WORDS;i++)assert(!fine_code(&fine_bus,&fx.unit,0));
            assert(fx.unit.legacy==delay_request);
        }
    }
    puts("PASS no stale repeats in either direction across all seven programs");
}
#endif
int main(int argc,char **argv){
    apply();instrument_boot();scan_library();publish();fm1_ms=2050;
#ifdef SWARA_F12_MODES
    if(argc==1){check_switches();return 0;}
#endif
    assert(argc==3);
    FILE *f=fopen(argv[2],"wb");assert(f);
    tour(f,atoi(argv[1]));assert(!fclose(f));
    return 0;
}
