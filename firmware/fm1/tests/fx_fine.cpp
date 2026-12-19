// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent wall-clock, tone and storage controls for the optional FM-1 path.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include "effects_fine.h"
using namespace std;
static double response(double hz,double fs,const int c[9]){
    auto z=polar(1.,-2*acos(-1.)*hz/fs);
    complex<double> h=c[8]/262144.;
    for(int k:{0,4})
        h*=(262144.+double(c[k])*z+double(c[k+1])*z*z)/
           (262144.+double(c[k+2])*z+double(c[k+3])*z*z);
    return 20*log10(abs(h));
}
static void reconstruction(){
    const int orig[]={FX_0_B1,FX_0_B2,FX_0_A1,FX_0_A2,FX_1_B1,FX_1_B2,FX_1_A1,FX_1_A2,FX_TRIM};
    const int fit[]={157041,18555,-144776,83564,78195,-15903,342339,164805,285321};
    double err=0,sum=0;
    for(int i=0;i<=19100;i++){
        double d=response(i,44100,fit)-response(i,20e6/510,orig);
        err=max(err,abs(d));sum+=d*d;
    }
    assert(err<.31 && sqrt(sum/19101)<.046);
    // Compare the actual fixed-point implementation against a direct SOS.
    double z[4]={},worst=0;
    FxDac d{};
    unsigned seed=138;
    for(int i=0;i<400000;i++){
        seed=1664525u*seed+1013904223u;
        int n=i<100000?((i&1)?32767:-32768):i<350000?int(seed>>16)-32768:0;
        double a=n/32768.;
        for(int k:{0,4}){
            double y=a+z[k/2];
            z[k/2]=(a*fit[k]-y*fit[k+2])/262144.+z[k/2+1];
            z[k/2+1]=(a*fit[k+1]-y*fit[k+3])/262144.;
            a=y;
        }
        int v=fine_dac(&d,n);
        worst=max(worst,abs(v/1048576.-a*fit[8]/262144.));
        if(i>360000)assert(abs(v)<128);
    }
    assert(worst<.00005);
    printf("PASS 44.1k magnitude vs board through 19100 Hz max %.6f RMS %.6f dB, implementation vs SOS peak %.8f FS\n",err,sqrt(sum/19101),worst);
}
static void clocks(){
    double comb=0,ring=0,loop=0;
    for(int i=0;i<=128;i++)assert(fine_poles[i]==lround((1-pow(1-i/256.,20000./22491))*32768));
    for(unsigned x=0;x<256;x++){
        FxFine f{};FxUnit s{};
        fx_reset(&s,FX_COMB_PLUS);
        fx_configure(&s,x,0,120);fine_configure(&f,&s);
        int hit=0;
        for(int i=0;i<=1152;i++){
            int y=fine_code(&f,&s,i?0:256);
            if(i && y){assert(y==256 && !hit);hit=i;}
        }
        assert(hit>0);
        comb=max(comb,abs(hit/44100.-fx_comb_delays[x]*510./20e6));
        fx_reset(&s,FX_RING);
        fx_configure(&s,x,255,120);fine_configure(&f,&s);
        ring=max(ring,abs(f.phase_step*44100./268435456-fx_phase_increment[x]*20e6/(510*65536)));
        fx_reset(&s,FX_LOOP);
        fx_configure(&s,x,0,120);fine_configure(&f,&s);
        s.recorded=1;
        for(unsigned j=0;j<256;j++){
            fx_configure(&s,j,255,120);fine_configure(&f,&s);
            double goal=fx_pitch_ratio[128-(j>>1)+(x>>1)]/256.;
            double actual=f.phase_step/1048576.*fx_delay_decimation[x]*22491/20000;
            loop=max(loop,abs(1200*log2(actual/goal)));
        }
    }
    assert(comb<=.5/44100 && ring<.000083 && loop<.035);
    for(unsigned k=1;k<=35;k++){
        FxFine f{};
        f.period=22491*k;
        int count=0;
        for(int i=1;i<=200000;i++){
            count+=fine_due(&f);
            assert(count==int((int64_t(i)*20000)/(22491*k)));
        }
    }
    printf("PASS 256 comb taps max %.5f us, ring max %.8f Hz, 35 clock ratios, 65536 looper pairs max %.5f cents\n",comb*1e6,ring,loop);
}
static void precision(){
    // A one-count impulse at the input of the Q15 store survives the
    // comb tap and then drains. The historical byte memory loses it.
    FxUnit old{},unit{};FxFine f{};
    fx_reset(&old,FX_COMB_PLUS);fx_reset(&unit,FX_COMB_PLUS);
    fx_configure(&old,128,255,120);fx_configure(&unit,128,255,120);fine_configure(&f,&unit);
    int seen=0;
    for(int i=0;i<44100;i++){
        assert(!fx_code(&old,fx_quantize(i?0:256)));
        int n=fine_code(&f,&unit,i?0:1);
        if(i && n){assert(n==1);++seen;}
    }
    assert(seen==1);
    for(int k=1;k<=128;k++)for(int x:{-32768,32767}){
        int y=x;
        for(int i=0;i<5000 && y;i++)y=fine_follow(0,y,fine_poles[k]);
        assert(!y);
    }
    for(int n=-32768;n<=32767;++n){
        for(int k:{0,1,127,254,255}){
            int y=fine_gain(n,k);
            assert(n==0?y==0:abs(y)<abs(n));
        }
    }
    puts("PASS quiet comb storage, both polarities drain and full Q15 feedback domain");
}
static void repeats(){
    // Same 997 Hz, -48 dBFS, short Delay, max return. Subtract the dry
    // term before the DAC, then measure AC separately from residual DC.
    double ac[2]={},dc[2]={};
    for(int fine=0;fine<2;fine++){
        FxFine f{};FxUnit u{};
        fx_reset(&u,FX_DELAY);fx_configure(&u,0,255,120);
        if(fine)fine_configure(&f,&u);
        double rate=fine?44100:20e6/510,sum=0,sq=0;
        int n=0;
        for(int i=0;i<2*rate;i++){
            int in=lround(32768*pow(10.,-48./20)*sin(2*acos(-1.)*997*i/rate));
            int code=fx_quantize(in*256);
            int wet=fine?fine_code(&f,&u,in)-in:16*(fx_code(&u,code)-code);
            if(i>=rate){sum+=wet;sq+=double(wet)*wet;++n;}
        }
        dc[fine]=sum/n;
        ac[fine]=sqrt(max(0.,sq/n-dc[fine]*dc[fine]));
    }
    printf("Quiet Delay return Q15 RMS AC %.4f -> %.4f, DC %.4f -> %.4f counts\n",ac[0],ac[1],dc[0],dc[1]);
    assert(ac[1]>75 && ac[0]<1 && abs(dc[1])<1);
    // Longest raw and filtered feedback programs, no denormal or hidden
    // recurrent state after a full-scale excitation. Include signed rails.
    for(int program:{FX_DUB,FX_RAW_DUB,FX_3_16}){
        FxFine f{};FxUnit u{};
        fx_reset(&u,program);fx_configure(&u,255,255,40);fine_configure(&f,&u);
        // Bound the exact number of trips from the negative rail. At
        // 255/256 one stored count survives up to 1389 trips (nearly
        // 26 minutes at 40 BPM). Allow two extra line lengths for I/O.
        int trips=0;
        for(int v=32768;v;v=v*u.feedback/256)++trips;
        assert(trips<=1389);
        int limit=44100+int(ceil((trips+2)*1280.*u.decimate*22491/20000));
        int last=0;
        for(int i=0;i<limit;i++){
            int z=fine_code(&f,&u,i<4410?32767:i<8820?-32768:0);
            if(z)last=i;
            if(i%44100==0 && i>=2*44100 && !u.input && !u.output && !u.held &&
               all_of(begin(f.line),end(f.line),[](int v){return !v;}))break;
        }
        assert(!u.input && !u.output && !u.held && all_of(begin(f.line),end(f.line),[](int v){return !v;}));
        printf("PASS program %d max time and feedback, last nonzero %.5f s, empty store\n",program,last/44100.);
    }
}
int main(){
    setbuf(stdout,nullptr);reconstruction();clocks();precision();repeats();
    unsigned seed=1739;
    for(unsigned p=1;p<=16;p++){
        FxUnit u{}; FxFine f{}; FxDac d{};
        fx_reset(&u,p);
        unsigned digest=0;
        for(unsigned i=0;i<500000;i++){
            seed=seed*1664525+1013904223;
            if(i%45==0){
                fx_configure(&u,(seed>>4)&255,(seed>>16)&255,40+seed%201);
                fine_configure(&f,&u);
            }
            int x=i<125000?((seed&1)?-32768:32767):i<400000?int(seed>>16)-32768:0;
            int y=fine_code(&f,&u,x);
            assert(y>=-32768 && y<=32767);
            int z=fine_dac(&d,y);
            assert(abs(z)<3*1048576);
            digest=digest*31u+unsigned(z);
        }
        printf("PASS Fine FX %02u 500000 frames %08x\n",p,digest);
    }
}
