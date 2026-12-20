// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>
#include "board_modes.h"
static void press(unsigned b){controls(1u<<b);}
static void turn(unsigned k,int n){host_enc[k]=n;controls(0);}
static void mixer(void){
    press(BTN_HOME);turn(ENC_ALGORITHM,-1);assert(nav.page==MIX);
    turn(ENC_KNOB1,-14);
    for(int i=0;i<14;i++){assert(pair.op==i);screen(1);turn(ENC_KNOB1,1);}
    turn(ENC_KNOB2,127);turn(ENC_KNOB3,127);turn(ENC_KNOB4,127);
    assert(pair.balance==127 && pair.sub==127 && pair.noise==127);
    turn(ENC_SELECT,-180);assert(pair.trim==180);
    press(BTN_SEL);assert(nav.page==VOICE);
    turn(ENC_KNOB1,180);turn(ENC_KNOB2,-100);turn(ENC_KNOB3,11);turn(ENC_KNOB4,-16);
    assert(!pair.trim && pair.motion.tone.track==-50 && pair.subshape==10 && !pair.mask);
    for(int i=0;i<16;i++){assert(pair.mask==i);screen(1);turn(ENC_KNOB4,1);}
    press(BTN_SEL);assert(nav.page==MIX);
    press(BTN_HOME);turn(ENC_ALGORITHM,1);
    for(int i=0;i<2;++i){
        assert(nav.page==(i?OSC2:OSC1));
        turn(ENC_KNOB1,-40);turn(ENC_KNOB2,127);turn(ENC_KNOB4,-127);
        for(int j=0;j<35;j++){
            assert(pair.shape[i]==j);turn(ENC_KNOB3,-96);turn(ENC_KNOB3,96);
            assert((i?pair.range2:mono.patch.range)==(j==10?12:48));
            screen(1);turn(ENC_KNOB1,1);
        }
        press(BTN_EDIT);
    }
    assert(nav.page==FILTER && !pair.balance && !pair.detune && pair.second==127 && mono.patch.timbre==127);
    press(BTN_EDIT);press(BTN_EDIT);assert(nav.page==MATRIX);press(BTN_EDIT);assert(nav.page==MIX);
    puts("PASS Mixer, Detail, all operators, masks and 35 shapes on both oscillators");
}
static void envelopes(void){
    press(BTN_ENV);assert(nav.page==ENV2);
#ifdef SWARA_F12_LIVE
    assert(envelope_speed==2);
    for(int e=0;e<2;e++){
        uint8_t *amp[]={&mono.patch.attack,&mono.patch.decay,&mono.patch.sustain,&mono.patch.release};
        sound_dirty=0;
        turn(ENC_SELECT,-32768);assert(!envelope_speed && !sound_dirty);
        for(int speed=0;speed<4;speed++){
            if(speed)turn(ENC_SELECT,1);
            assert(envelope_speed==speed);
            int step=1<<speed;
            for(int i=0;i<4;i++){
                uint8_t *x=e?pair.motion.env1+i:amp[i];
                unsigned k=ENC_KNOB1+i;
                *x=32;fm1_ms=UINT32_MAX-40;
                for(int j=0;j<5;j++){fm1_ms+=18;turn(k,1);assert(*x==32+(j+1)*step);}
                fm1_ms+=200;turn(k,-1);assert(*x==32+4*step);
                turn(k,-4);assert(*x==32);
                turn(k,32767);assert(*x==127);
                turn(k,-32768);assert(!*x);
                for(int j=1;j<=127/step;j++){turn(k,1);assert(*x==j*step);}
                turn(k,1);assert(*x==127);
            }
            screen(0);
        }
        turn(ENC_SELECT,32767);assert(envelope_speed==3);
        press(BTN_ENV);assert(nav.page==(e?ENV2:ENV1) && envelope_speed==3);
    }
    press(BTN_HOME);recall_xt(12);press(BTN_ENV);
    assert(nav.page==ENV2 && envelope_speed==3);
    puts("PASS AMP first, SELECT 1x/2x/4x/8x, all eight ADSR parameters, clamps, batches, reversal, timer wrap and recall");
#else
    for(int e=0;e<2;e++){
        uint8_t *amp[]={&mono.patch.attack,&mono.patch.decay,&mono.patch.sustain,&mono.patch.release};
        for(int i=0;i<4;i++){
            uint8_t *x=e?pair.motion.env1+i:amp[i];
            unsigned k=ENC_KNOB1+i;
            *x=0;fm1_ms=UINT32_MAX-40;
            for(int j=0;j<20;j++){fm1_ms+=18;turn(k,1);}
            assert(*x==127);turn(k,-1);assert(*x==126);
            fm1_ms+=200;turn(k,-1);assert(*x==125);
            fm1_ms+=10;turn(k,-4);assert(*x==121);
            for(int j=0;j<121;j++){fm1_ms+=90;turn(k,-1);assert(*x==120-j);}
            screen(1);
        }
        press(BTN_ENV);assert(nav.page==(e?ENV2:ENV1));
    }
    press(BTN_ENV);press(BTN_HOME);press(BTN_ENV);assert(nav.page==ENV2);
    puts("PASS AMP first, eight full-range ADSR controls, slow, fast, reversal, backlog, wrap and re-entry");
#endif
}
static void globals(void){
    press(BTN_GLO);assert(nav.page==GLOBAL);
    play(65,110);turn(ENC_KNOB1,-1);assert(status==9 && filter_patch.on);
    stop(65);turn(ENC_KNOB1,-1);assert(!filter_patch.on);
    turn(ENC_KNOB2,1);turn(ENC_KNOB3,-1);assert(fx_lock && !seq_lock);
    pair.motion.fx=(FxPatch){.on=1,.program=3,.x=100,.y=30};
    TEST_BOARD_MODE(1);space=(CloudPatch){.on=1,.mix=108,.decay=110,.damp=44};
    FxPatch f=pair.motion.fx;CloudPatch c=space;unsigned serial=pair.motion.recall;
    pattern.swing=44;clk_run=1;kind=0;browse[0]=9;sound_dirty=0;
    page_to(LOAD);press(BTN_SEL);
    assert(loaded_program==9 && pattern.swing==44 && clk_run && !filter_patch.on);
    assert(!memcmp(&f,&pair.motion.fx,sizeof f) && !memcmp(&c,&space,sizeof c));
    assert(TEST_FINE_SELECTED && pair.motion.recall==serial);
    press(BTN_FX);turn(ENC_KNOB2,-1);assert(pair.motion.fx.x==99);
    clk_run=0;press(BTN_GLO);turn(ENC_KNOB2,-1);
    recall_xt(12);assert(!TEST_FINE_SELECTED && !space.on && pair.motion.recall==serial+1);
    for(int p=GLOBAL;p<=PANIC;p++){
        assert(nav.page==p);screen(1);press(BTN_GLO);
    }
    assert(nav.page==GLOBAL);turn(ENC_ALGORITHM,-1);assert(nav.page==PANIC);
    turn(ENC_SELECT,1);assert(nav.page==TIMING);
    press(BTN_GLO);assert(nav.page==GLOBAL);
    page_to(FILTER);turn(ENC_SELECT,1);assert(!filter_patch.on);
    puts("PASS Performance, MIDI, Clock, System, guarded Dry, running companion skip, FX lock and live edit");
}
int main(void){
    apply();instrument_boot();scan_library();publish();
    mixer();envelopes();globals();
    return 0;
}
