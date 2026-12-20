// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>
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
}
int main(void){
    apply();instrument_boot();scan_library();publish();
    mixer();envelopes();
    return 0;
}
