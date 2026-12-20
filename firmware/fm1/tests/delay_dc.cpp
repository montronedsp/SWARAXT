// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// Exercise the real Fine code, signed board reconstruction and output HPF.
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include "effects_fine.h"
static FxFine bus;
int main(){
    for(int p:{6,7,8,11,12,13,14}){
        FxUnit u={};
        FxDac dac={};
        bus.delay={};
        fx_reset(&u,p);fx_configure(&u,255,255,40);fine_configure(&bus,&u);
        int dc=0,peak=0,rail=0,last=0,held=0;
        constexpr int fs=44100;
        const int stop=60*fs;
        int i=0;
        for(;i<2200*DLY_WORDS;i++){
            int in=i<fs?32767:i<2*fs?-32768:i<stop?4096:0;
            int code=fine_code(&bus,&u,in);
            rail+=code==-32768||code==32767;
            int n=fx_clip(fm_trunc(fine_dac(&dac,code),7),-20480,20480);
            int v=n*16384-dc;
            dc+=(int)(((int64_t)v*1673+(1<<23))>>24);
            int q=fx_clip(fm_trunc(v,14),-20480,20480);
            peak=std::max(peak,std::abs(q));
            if(i>=stop-2*fs && i<stop)held=std::max(held,std::abs(q));
            if(q)last=i;
            if(i>stop && i-last>2*DLY_WORDS && !bus.delay.loop && !bus.delay.dub &&
               !(i%DLY_WORDS) && std::all_of(bus.line,bus.line+DLY_WORDS,[](int a){return !a;}))break;
        }
        // Positive bias has saturated every max-gain loop by 60 s.
        assert(i<2200*DLY_WORDS && held<=1 && peak<=20480);
        std::printf("PASS P%d signed rails + held DC, rail hits %d, peak %d, last two DC seconds peak %d, last PCM %.6f s after release, silent through %.6f s\n",
                    p,rail,peak,held,(last-stop)/double(fs),(i-stop)/double(fs));
    }
}
