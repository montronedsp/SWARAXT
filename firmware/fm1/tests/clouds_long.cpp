// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cassert>
#include <cmath>
#include <algorithm>
#include <cstring>
#include "clouds/dsp/frame.h"
#include "clouds/dsp/fx/reverb.h"
#include "clouds_rate.h"
static clouds::Reverb ref;
static uint16_t orig[16384];
static int16_t d[16384];
static CloudCore b;
static CloudBus bus;
int main(){
    cloud_prepare();
    ref.Init(orig);ref.set_amount(1);ref.set_input_gain(.2f);ref.set_diffusion(.7f);
    ref.set_time(.98f);ref.set_lp(.97f);
    cloud_init(&b);
    double origPeak=0,portPeak=0;
    int aLast=0,bLast=0;
    for(int j=0;j<240000;j++){
        clouds::FloatFrame block[32]={};
        float a=j<1000?1:j<2000?-1:0;
        for(auto &v:block)v={a,a};
        ref.Process(block,32);
        for(auto &v:block){
            auto w=cloud_tick(&b,d,(int)(a*4194304),cloud_time(127),cloud_lp(0));
            double x=std::max(fabs(v.l),fabs(v.r)),y=std::max(abs(w.l),abs(w.r))/2097152.;
            if(x)aLast=j;if(y)bLast=j;
            origPeak=std::max(origPeak,x);portPeak=std::max(portPeak,y);
        }
    }
    printf("240 s full-scale +/- DC then silence at maximum time, ref peak %.7f fixed %.7f last nonzero ms %d / %d\n",origPeak,portPeak,aLast,bLast);
    fflush(stdout);
    assert(aLast<239000 && bLast<239000);
    assert(!b.lp[0] && !b.lp[1]);
    cloud_init(&bus.core);bus.time=cloud_time(127);bus.lp=cloud_lp(0);
    unsigned seed=17,over=0,knees=0;
    for(int i=0;i<300000;i++){
        assert(cloud_headroom(i)==-cloud_headroom(-i));
        assert(cloud_headroom(i)<=24575 && cloud_headroom(i+1)>=cloud_headroom(i));
        if(i<=22528)assert(cloud_headroom(i)==i);
    }
    double mean[2]={},square[2]={};int peak=0;
    for(unsigned i=0;i<44100u*600u;i++){
        unsigned sec=i/44100;
        seed=1664525u*seed+1013904223u;
        int x=sec<300?(int)(seed>>16)-32768:0;
        // First minute with feedback and brightness at the ceiling.
        unsigned h=i/256;
        int k=sec<60 || sec>=300?127:(int)((h*53)&127);
        int l=sec<60 || sec>=300?0:(int)((h*29)&127);
        auto v=cloud_rate(&bus,d,x,cloud_time(k),cloud_lp(l));
        int j=0;
        for(int w:{v.l,v.r}){
            int n=x+cloud_mul(w-x,cloud_mix(127));
            if(abs(n)>32767)++over;
            int guarded=cloud_headroom(n);
            knees+=guarded!=n;
            n=guarded;
            assert(abs(n)+8192<=32767);
            peak=std::max(peak,abs(n));
            if(sec<300){mean[j]+=n;square[j]+=double(n)*n;}
            if(sec>=590)assert(n==0);
            ++j;
        }
        if(i%441==440)assert(bus.phase==0);
    }
    printf("PASS 10 min converter / noise / automation / drain, protected peak %d knee uses %u unprotected over-range %u of 26460000 stimulated channel samples, mean %.5f %.5f RMS %.3f %.3f\n",peak,knees,over,mean[0]/13230000,mean[1]/13230000,sqrt(square[0]/13230000),sqrt(square[1]/13230000));
}
