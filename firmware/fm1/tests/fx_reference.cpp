// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Link the unmodified desktop Classic board and compare serialized native samples.
#include "BoardProcessor.h"
#include "BoardPostDacFilter.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include "effects.h"
using namespace swaraxt::board;

int main(){
    for(int q=-8*8388608;q<=8*8388608;q+=17)
        assert(fx_quantize(q)==std::clamp((int)std::round(q/4096.),-2048,2047));
    for(int code=-2048;code<2048;++code){
        for(int d=-1;d<=1;++d){
            int q=code*4096+2048+d;
            assert(fx_quantize(q)==std::clamp((int)std::round(q/4096.),-2048,2047));
        }
    }
    setbuf(stdout,nullptr);
    unsigned seed=0x46583038;
    puts("program,frames,raw_mismatches,dac_max_error,dac_rms_error");
    for(int p=1;p<=16;++p){
        BoardProcessor desktop;
        BoardPostDacFilter filter;
        BoardControl c;
        c.effect=effectFromChoice(p);
        desktop.reset(c.effect);
        FxUnit u{};
        FxDac dac{};
        fx_reset(&u,p);
        unsigned count=0;
        double max_err=0,sum=0;
        for(int j=0;j<12500;++j){
            if(j==0 || j==6100 || j==9220){
                desktop.silenceSoundingState(c.effect);filter.reset();
                fx_stop(&u);dac={};
            }
            // Empty replay, long record / replay, panic, held replay then CV change.
            c.cv1=j<5120?(j>>4):j<9720?201:(j*13)&255;
            c.cv2=p==FX_LOOP?(j<10?255:j<3100?0:j<6200?128:j<6800?140:j<8000?51:j<9700?254:(j&255)):
                j<5120?(j*37)&255:j<9720?255:(j*17)&255;
            c.tempo=j<5120?40+(j%201):j<9720?40:(j*31)&255;
            fx_configure(&u,c.cv1,c.cv2,c.tempo);
            FloatBlock b{};
            int q[40];
            for(int i=0;i<40;i++){
                seed=1664525u*seed+1013904223u;
                q[i]=j<1024?(((j*40+i)&4095)-2048)*4096:j<6000?int(seed&0x1ffffff)-16777216:
                     j<9700?0:((seed&0x80000000u)?8388608:-8388608);
                b[i]=q[i]/8388608.f;
            }
            desktop.processClassicFx(b,c);
            for(int i=0;i<40;i++){
                int code=fx_code(&u,fx_quantize(q[i]));
                if(code!=b[i]*2048){
                    std::fprintf(stderr,"program %d block %d sample %d CV %u %u got %d expected %g\n",p,j,i,c.cv1,c.cv2,code,b[i]*2048);
                    return 1;
                }
                double err=fx_dac(&dac,code)/1048576.-filter.process(b[i]);
                max_err=std::max(max_err,std::abs(err));sum+=err*err;++count;
            }
            assert(u.recorded==desktop.hasValidLoop() && !!u.hold==desktop.loopPlaybackHeld());
        }
        // Keep reconstruction error below 0.125 of a native DAC step.
        printf("%d,%u,0,%.9g,%.9g\n",p,count,max_err,std::sqrt(sum/count));
        assert(max_err<1./16384);
    }
}
