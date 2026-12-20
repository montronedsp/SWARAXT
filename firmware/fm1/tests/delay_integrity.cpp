/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests of the exact fixed-rate kernel, including stale-memory isolation. */
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "effects_fine.h"
static FxFine bus;
static FxUnit u;
static void init(int p,int x,int bpm){
    std::memset(&bus,0x55,sizeof bus); // deliberately dirty previous lifetime
    bus.delay=FineDelay{};fx_reset(&u,p);
    assert(fine_code(&bus,&u,17)==17); // no controls yet
    fx_configure(&u,x,255,bpm);fine_configure(&bus,&u);
}
static void times(){
    int count=0;double worst=0,grid=0,lo=1e9,hi=0;
    for(int p:{6,7,8,11,12,13,14})for(int j=0;j<(p<9?256:201);++j){
        int bpm=p<9?120:40+j;
        int k=p<9?j:(p==11?bpm*3:p==12?bpm*9/4:p==13?bpm*3/2:bpm)-40;
        int n=p<9?fx_delay_duration[k]*fx_delay_decimation[k]:
                  fx_tap_delay_duration[k]*fx_tap_delay_decimation[k];
        double expected=n*44100.0*510/20000000;
        init(p,p<9?j:255,bpm);
        auto &t=bus.delay.current;
        assert(t.frames>=2204 && t.frames+2<DLY_WORDS);
        worst=std::max(worst,std::abs(t.frames+t.frac/16384.-expected));
        if(p>10)grid=std::max(grid,std::abs(expected-44100.*(p==11?15:p==12?20:p==13?30:45)/bpm));
        lo=std::min(lo,expected);hi=std::max(hi,expected);
        // Place the cursor at the first return. The four echo weights
        // must recover the impulse centroid, including fractional time.
        double sum=0,moment=0;
        for(int i=-1;i<=2;++i){
            unsigned age=t.frames+i;
            bus.line[0]=16384;
            for(int j=-4;j<=4;j++)if(j)bus.line[j<0?DLY_WORDS+j:j]=0;
            auto r=delay_read(bus.line,age,age,&t);
            sum+=r.wet;moment+=age*double(r.wet);
        }
        assert(sum==16384*32 && std::abs(moment/sum-expected)<.000032);
        ++count;
    }
    assert(worst<.000032);
    printf("PASS %d time settings, %.6f..%.6f frames, worst %.9f frame vs ROM, inherited sync grid error %.4f ms\n",count,lo,hi,worst,grid/44.1);
}
static void decay(int p){
    init(p,255,40);
    int last=0;
    for(int i=0;i<2100*DLY_WORDS;i++){
        int n=i<4410?32767:i<8820?-32768:0;
        int y=fine_code(&bus,&u,n);
        assert(y>=-32768 && y<=32767);
        if(y)last=i;
        if(i>2*DLY_WORDS && !(i%DLY_WORDS) && !bus.delay.loop && !bus.delay.dub &&
           std::all_of(bus.line,bus.line+DLY_WORDS,[](int a){return !a;})){
            for(int j=0;j<DLY_WORDS;j++)assert(fine_code(&bus,&u,0)==0);
            std::printf("PASS program %d last signal %.6fs, empty memory and one silent wrap at %.6fs\n",p,last/44100.,i/44100.);
            return;
        }
    }
    std::fprintf(stderr,"program %d last signal %d, loop %d, dub %d, fb %d\n",p,last,bus.delay.loop,bus.delay.dub,bus.delay.feedback);assert(false);
}
static void edits(){
    unsigned rnd=1229;
    for(int p:{6,7,8,11,12,13,14}){
        init(p,255,40);
        for(int i=0;i<2*DLY_WORDS;i++)assert(fine_code(&bus,&u,0)==0);
        for(int i=0;i<400000;i++){
            rnd=rnd*1664525u+1013904223u;
            if(i%45==0){
                fx_configure(&u,rnd&255,(rnd>>12)&255,40+((rnd>>16)%201));
                fine_configure(&bus,&u);
            }
            int prev=bus.delay.mix,fb=bus.delay.feedback;
            int y=fine_code(&bus,&u,i<150000?((rnd&1)?32767:-32768):int(rnd>>16)-32768);
            assert(y>=-32768 && y<=32767 && u.write<DLY_WORDS);
            assert(std::abs(bus.delay.mix-prev)<=1 && std::abs(bus.delay.feedback-fb)<=1);
            assert(bus.delay.fade<DLY_FADE && bus.delay.age<=DLY_WORDS);
        }
    }
    init(FX_DELAY,0,120);
    for(int i=0;i<3*DLY_WORDS;i++){
        if(!(i%45)){fx_configure(&u,(i/45)&255,255,120);fine_configure(&bus,&u);}
        int wet=fine_code(&bus,&u,5000)-5000;
        if(i>DLY_WORDS)assert(wet==4980);
    }
    puts("PASS all 7 dirty resets, 2.8 million stressed frames, signed rails, no discontinuity on constant-input time changes");
}
int main(){
    times();edits();for(int p:{6,7,8,11,12,13,14})decay(p);
}
