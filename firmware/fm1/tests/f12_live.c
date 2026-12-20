/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Exercise the host panel and audio event loop during internal playback.
 * These are synthetic detents, not a hardware scan or a timing benchmark. */
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
static void press(unsigned b){controls(1u<<b);}
static void tick(unsigned dt){
    static unsigned samples;
    samples+=dt*441;
    while(samples>=2560){
        int32_t pcm[512]={0};
        publish();app_audio(pcm,256);seq_output();cloud_service();
        samples-=2560;
        assert(clk_run && !filter_trip);
    }
    fm1_ms+=dt;
}
static void detent(unsigned i,int n,unsigned dt){
    tick(dt);host_enc[ENC_KNOB1+i]=n;controls(0);
}
static void select_speed(int speed){
    static uint16_t before[240*240];
    int old=envelope_speed;
    screen(1);memcpy(before,fb,sizeof before);
    Sound a,b;
    capture(&a,&mono.patch,&pair,&filter_patch,patch_name);
    unsigned dirty=sound_dirty,edit=motion_edit;
    host_enc[ENC_SELECT]=speed-old;controls(0);screen(0);
    capture(&b,&mono.patch,&pair,&filter_patch,patch_name);
    assert(envelope_speed==speed && !memcmp(&a,&b,sizeof a));
    assert(dirty==sound_dirty && edit==motion_edit);
    if(old!=speed)assert(memcmp(before,fb,sizeof before));
    memcpy(before,fb,sizeof before);screen(1);
    assert(!memcmp(before,fb,sizeof before));
}
static void legacy_board(void){
    // Inject an old schema-4 bank in simulated storage. Quality was live-only.
    Library old={.magic=0x35464d53u,.schema=4,.generation=42};
    for(int i=0;i<2;++i){
        capture(&old.patch[i],&mono.patch,&pair,&filter_patch,(Label){"LEGACY"});
        old.tone[i]=pair.motion.tone;
        old.fx[i]=(FxPatch){FX_DUB,47,38,i};
    }
    old.checksum=bank_crc(&old);
    assert(!blob_save(0,&old,sizeof old));scan_library();
    assert(bank.generation==42 && !fx_lock);
    for(int i=1;i>=0;i--){
        assert(load_sound(SOUND_ROM+i,0)==5);
        assert(!memcmp(&pair.motion.fx,&old.fx[i],sizeof(FxPatch)));
        tick(36);
        assert(fx.unit.program==(i?FX_DUB:FX_OFF) && !fx.step && !space.on);
        Library readback;
        assert(!test_writes && !blob_load(0,&readback,sizeof readback));
        assert(!memcmp(&readback,&old,sizeof old));
    }
    puts("PASS legacy schema 4 during PLAY, enabled recall runs Fine, bypass stays off and old bank remains intact");
}
int main(void){
    apply();instrument_boot();scan_library();publish();fm1_ms=2050;
    assert(cfg.tempo==120);press(BTN_PLAY);tick(12);assert(clk_run);
    unsigned start=playhead,advanced=0;
    for(int e=0;e<2;e++){
        press(BTN_ENV);assert(nav.page==(e?ENV1:ENV2));
        uint8_t *amp[]={&mono.patch.attack,&mono.patch.decay,&mono.patch.sustain,&mono.patch.release};
        const unsigned dt[]={18,24,25,50,51,80};
        for(int k=0;k<4;k++){
            select_speed(k);
            int step=1<<k;
            for(unsigned i=0;i<4;i++){
                uint8_t *v=e?&pair.motion.env1[i]:amp[i];
                for(int j=0;j<6;j++){
                    *v=30;
                    for(int n=1;n<=4;n++){detent(i,1,dt[j]);assert(*v==30+n*step);}
                    detent(i,-1,12);assert(*v==30+3*step);
                    detent(i,-3,12);assert(*v==30);
                    advanced|=(start!=playhead);
                }
                *v=0;tick(90);
                for(unsigned j=0;j<14;j++)detent(i,1,18);
                assert(*v==14*step);
                *v=0;tick(90);
                for(unsigned j=0;j<7;j++)detent(i,2,36);
                assert(*v==14*step);
            }
            printf("PASS %s K1-K4 at %dx, 14 single clicks and 7 paired reads both give %d\n",
                   e?"FILTER":"AMP",step,14*step);
        }
    }
    assert(advanced && clk_run);
    puts("PASS 120 BPM playing, speeds independent of timing, incremental LCD matches forced redraw, no patch edits from SELECT");
    legacy_board();
    return 0;
}
