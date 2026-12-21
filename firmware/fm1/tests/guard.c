// SPDX-License-Identifier: GPL-3.0-only
// Test the exact smoke state machine via Dinghy's host HAL. No device I/O.
#define main dinghy_host_main
#ifdef FM_VOICE_TEST
#include "swara.c"
#else
#include "dinghy.c"
#endif
#undef main
#include <assert.h>
int main(void){
    assert(STORE_MAGIC==0x314d4653u);
    fm1_ms=1000;
#ifdef SWARA_F12_RC
    setup_boot();
#endif
    assert(safe_sector());
    dirty=1;clk_run=1;assert(store_setup()==2 && dirty);clk_run=0;
    fm1_in.notes=1;assert(store_setup()==2 && dirty);fm1_in.notes=0;
#ifdef SWARA_F12_RC
    cfg.tempo=preferred_tempo=181;assert(store_setup()==1 && !dirty);
    cfg.tempo=preferred_tempo=120;
    setup_boot();
    assert(cfg.tempo==181 && clk_tempo==181);
    memset(test_prefs[0],99,4096);
    setup_boot();dirty=1;
    assert(store_setup()==3 && dirty && test_prefs[0][4]==99);
#else
    cfg.tempo=181;assert(store_setup()==1 && !dirty);
    Setup copy={0};
    assert(!settings_load(&copy,sizeof copy) && valid(&copy) && copy.tempo==181);
    host_set[4]=99; /* foreign schema */
    dirty=1;
    assert(store_setup()==3 && dirty && host_set[4]==99);
#endif
    for(int id=0;id<7;id++){
        memset(&nav,0,sizeof nav);
        for(int i=0;i<50;i++){
            host_enc[id]=1;controls(0);assert(host_enc[id]==0);
            if(i%7==0)fm1_ms+=70;
        }
        for(int i=0;i<50;i++){host_enc[id]=-1;controls(0);assert(host_enc[id]==0);}
        assert(valid(&cfg));
    }
    page_to(HOME);clk_ext_quarter=22050;
    int before=cfg.tempo;
    host_enc[ENC_SELECT]=5;host_enc[ENC_KNOB3]=-10;controls(0);assert(cfg.tempo==before);
    for(int p=0;p<PAGES;p++){page_to(p);controls(1u<<BTN_HOME);assert(nav.page==HOME);}
    printf("PASS RAM settings refusal/readback, 700 simulated detents, external lock, HOME from %d pages\n",PAGES);
}
