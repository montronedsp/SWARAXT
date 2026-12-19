// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include "clouds/dsp/frame.h"
#include "clouds/dsp/fx/reverb.h"
#include "clouds.h"
static int16_t d[CLOUD_SIZE];
static CloudCore s;
static void check(){
    for(int k: {67,25}){
        cloud_init(&s);
        auto &o=s.lfo[k==25];
        stmlib::CosineOscillator osc;
        osc.Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>((k==67?.5f:.3f)/32000.f*32.f);
        double worst=0;
        for(int i=0;i<3600000;i++){
            int n=cloud_lfo_step(&o,k);
            float y=osc.Next();
            double e=fabs(y-n/16777216.);
            if(e>2e-7){fprintf(stderr,"LFO %d %d %.9f %.9f\n",k,i,y,n/16777216.);abort();}
            worst=std::max(worst,e);
        }
        printf("PASS 1 h LFO %d peak error %.10g\n",k,worst);
    }
    for(int x=-18000000;x<18000000;x+=7){
        int n=(int16_t)clouds::DataType<clouds::FORMAT_12_BIT>::Compress(x/2097152.f);
        assert(n==cloud_store(x));
    }
    for(int i=0;i<32768;i++){
        d[0]=32767;d[1]=-32768;
        int n=cloud_tap(d,0,0,i,2);
        assert(fabs(n-(32767*512-65535.*i/64.))<=.5);
    }
    puts("PASS delay encoding, rails and all interpolation fractions");
    memset(d,0x55,sizeof d);
    cloud_init(&s);
    for(int i=0;i<320000;i++){
        auto v=cloud_tick(&s,d,0,32113,31785);
        assert(!v.l && !v.r);
    }
    puts("PASS stale ring suppressed and silence exact");
}
int main(int argc,char **){
    if(argc==1){check();return 0;}
    cloud_init(&s);
    float in[67],out[32][2];
    while(fread(in,sizeof in,1,stdin)==1){
        int time=lroundf((.35f+.63f*in[0])*32768);
        int lp=lroundf((.6f+.37f*in[1])*32768);
        for(int i=0;i<32;++i){
            auto v=cloud_tick(&s,d,lroundf((in[3+2*i]+in[4+2*i])*2097152),time,lp);
            out[i][0]=v.l/2097152.f;out[i][1]=v.r/2097152.f;
        }
        assert(fwrite(out,sizeof out,1,stdout)==1);
    }
}
