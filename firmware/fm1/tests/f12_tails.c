/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Run each mode in a fresh process. Compare the PCM against mode 0.
 * A locked recall of the same patch must keep both effects' state.
 * An unlocked recall must audibly change the output (negative control). */
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>
#include "board_modes.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc,char **argv){
    assert(argc==4);
    int mode=atoi(argv[1]),fine=atoi(argv[2]);
    assert(mode>=0 && mode<=3 && (fine==0 || fine==1));
    FILE *f=fopen(argv[3],"wb");
    assert(f);
    apply();instrument_boot();scan_library();
    pair.motion.fx=(FxPatch){FX_DUB,47,35,1};
    TEST_BOARD_MODE(fine);
    space=(CloudPatch){98,118,55,1};
    seq_lock=1;fx_lock=mode!=3;
    unsigned serial=pair.motion.recall,stereo=0;
    for(int i=0;i<640;i++){
        if(i==8)play(53,110);
        if(i==88)stop(53);
        if(i==176){
            assert(cloud_busy && TEST_FINE_ACTIVE==fine && fx.unit.program==FX_DUB);
            if(mode==1 || mode==3){
                kind=0;browse[0]=FLO_BASS;page_to(LOAD);controls(1u<<BTN_SEL);
                assert(status==5);
            }else if(mode==2){
                pc_enabled=1;pc_factory=1;
                program_message(1,0xc0,FLO_BASS,0);
                assert(pc_pending);program_apply();
                assert(!pc_pending && status==5);
            }
            assert(pair.motion.recall==serial+(mode==3));
            assert(space.on==fx_lock && pair.motion.fx.on==fx_lock);
        }
        int32_t pcm[512]={0};
        publish();app_audio(pcm,256);cloud_service();
        assert(!filter_trip && !cloud_trip && cloud_done==cloud_posted);
        fm1_ms+=6;
        if(i>=176){
            for(int j=0;j<512;j+=2)stereo+=pcm[j]!=pcm[j+1];
            assert(fwrite(pcm,sizeof pcm,1,f)==1);
        }
    }
    assert(!fclose(f));
    if(fx_lock)assert(stereo>1000);
    printf("PASS mode %d fine %d, post-recall stereo differences %u\n",mode,fine,stereo);
    return 0;
}
