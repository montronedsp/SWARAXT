// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent time-domain oracle. Each reservation has its own cursor,
// unpacked Q21 memory and wide products. No shared ring or age masking.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "stmlib/dsp/cosine_oscillator.h"
#define CLOUD_COMPARE_R2 1
#include "clouds_native.h"
using std::max;
using std::min;
static int16_t high[CLOUD_WORDS];
static uint8_t low[CLOUD_WORDS/2];
static CloudMemory bank={high,low,0,0};
static NativeCloud bus;
static int mult(int x,int k){return int((int64_t(x)*k+16384)>>15);}
static int quant(int x,int mode){
    int step=mode==1?512:mode==2?32:1;
    return max(-16777216,min(16777216-step,x/step*step));
}
struct Line {
    std::vector<int> data;
    int pos=0,tail;
    explicit Line(int old) : tail(int(std::lround(old*44100./32000.))){data.resize(tail+2);}
    void advance(){if(++pos==int(data.size()))pos=0;}
    int index(int offset) const {
        assert(offset>=0 && offset<int(data.size()));
        return pos>=offset?pos-offset:pos-offset+int(data.size());
    }
    int read(int offset)const{return data[index(offset)];}
    int tap(int q)const{
        int i=q/32768;
        int a=read(i),b=read(i+1);
        return a+mult(b-a,q%32768);
    }
    void write(int a,int mode,int offset=0){data[index(offset)]=quant(a,mode);}
    int ap(int x,int k,int mode){
        int delayed=read(tail);
        int a=x+(k<0?-mult(delayed,-k):mult(delayed,k));
        write(a,mode);
        return delayed+(k<0?mult(a,-k):-mult(a,k));
    }
};
struct Oracle {
    Line a{112},b{161},c{240},d{398},e{1652},f{2037},g{3410},h{1912},j{1662},k{4781};
    int left=0,right=0;
    CloudStereo tick(int input,int mode,int time,int lp,int smear,int tank){
        for(auto line:{&a,&b,&c,&d,&e,&f,&g,&h,&j,&k})line->advance();
        a.write(a.tap(smear),mode,138);
        int x=mult(input*128,6554);
        for(auto line:{&a,&b,&c,&d})x=line->ap(x,22938,mode);
        left+=mult(x+mult(k.tap(tank),time)-left,lp);
        int l=f.ap(e.ap(left,-22938,mode),22938,mode);
        g.write(l,mode);
        right+=mult(x+mult(g.read(g.tail),time)-right,lp);
        int r=j.ap(h.ap(right,22938,mode),-22938,mode);
        k.write(r,mode);
        return {max(-122880,min(122880,(l+16)>>5)),max(-122880,min(122880,(r+16)>>5))};
    }
};
static void init(int mode,int time,int lp){
    std::memset(high,0xb7,sizeof high);
    std::memset(low,0xa9,sizeof low);
    native_format(&bank,mode==2);
    native_init(&bus,time,lp);
}
static void check(){
    for(int k=0;k<128;k++){
        double old=cloud_lp(k)/32768.;
        assert(native_pole[k]==std::lround((1-std::pow(1-old,320./441))*32768));
    }
    for(int mode=1;mode<=2;mode++){
        init(mode,cloud_time(127),native_pole[0]);
        for(int x=-17000000;x<17000000;x+=7){
            unsigned i=unsigned(x+17000000)%CLOUD_WORDS;
            int adjacent=native_read(&bank,i^1);
            native_write(&bank,i+CLOUD_WORDS,x);
            assert(native_read(&bank,i)*32==quant(x,mode));
            assert(native_read(&bank,i^1)==adjacent);
        }
        for(int f=0;f<32768;f++){
            assert(native_weight(1048575,f)==mult(1048575*32,f));
            assert(native_weight(-1048575,f)==mult(-1048575*32,f));
        }
        for(int i=0;i<2*CLOUD_WORDS;i++){
            auto z=native_tick(&bus,&bank,0,cloud_time(127),native_pole[0]);
            assert(z.l==0 && z.r==0);
        }
        std::printf("PASS mode %d signed rails, adjacent nibble, interpolation and stale memory silence\n",mode);
    }
    // Compare the interpolated trajectory to the real upstream oscillator.
    init(1,0,0);
    stmlib::CosineOscillator osc[2];
    osc[0].Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(.0005f);
    osc[1].Init<stmlib::COSINE_OSCILLATOR_APPROXIMATE>(.0003f);
    double goal[2]={70,4780},worst=0,step=0,prior[2]={70*441./320,4780*441./320};
    int count=0;
    for(int ms=1;ms<=120000;ms++){
        int n=(ms*441+9)/10-count;
        count+=n;
        double start[2]={goal[0],goal[1]};
        goal[0]=10+60.*osc[0].Next();goal[1]=4680+100.*osc[1].Next();
        for(int i=1;i<=n;i++){
            native_modulation(&bus);
            for(int j=0;j<2;j++){
                double actual=(j?bus.core.tank:bus.core.smear)/32768.;
                double expected=(start[j]+(goal[j]-start[j])*i/n)*441./320;
                worst=max(worst,std::abs(actual-expected));
                step=max(step,std::abs(actual-prior[j]));
                prior[j]=actual;
            }
        }
        assert(!bus.left);
    }
    assert(count==44100*120 && worst<.0001 && step<.005);
    std::printf("PASS stmlib trajectory 120 s peak error %.8f sample, max step %.8f sample\n",worst,step);
    unsigned seed=99;
    for(int mode=1;mode<=2;mode++){
        init(mode,cloud_time(127),native_pole[0]);
        Oracle ref;
        int last=0,peak=0;
        for(int i=0;i<44100*240;i++){
            int in=i<44100?32767:i<88200?-32768:0;
            auto v=native_tick(&bus,&bank,in,cloud_time(127),native_pole[0]);
            if(v.l || v.r)last=i;
            peak=max(peak,max(std::abs(v.l),std::abs(v.r)));
            if(i<44100*10){
                auto w=ref.tick(in,mode,bus.time,bus.lp,bus.core.smear,bus.core.tank);
                assert(w.l==v.l && w.r==v.r);
            }
        }
        assert(last<44100*239 && !bus.core.lp[0] && !bus.core.lp[1]);
        std::printf("PASS mode %d full-scale reversal and DC drain 240 s, last nonzero %.5f s, raw peak %d\n",mode,last/44100.,peak);
        init(mode,cloud_time(127),native_pole[0]);
        Oracle edit;
        int changes=0,protected_peak=0;
        for(int i=0;i<44100*180;i++){
            seed=1664525u*seed+1013904223u;
            int x=i<44100*120?int(seed>>16)-32768:0;
            int time=cloud_time(i<44100*60?127:(i/256*53)&127);
            int lp=native_pole[i<44100*60?0:(i/256*29)&127];
            int fmt=i<44100*60?mode:1+((i/256)&1);
            native_format(&bank,fmt==2);
            auto v=native_tick(&bus,&bank,x,time,lp);
            if(i<44100*65){
                auto w=edit.tick(x,fmt,bus.time,bus.lp,bus.core.smear,bus.core.tank);
                assert(w.l==v.l && w.r==v.r);
                if(fmt!=mode)changes++;
            }
            for(int y:{v.l,v.r}){
                assert(i<44100*170 || y==0);
                int out=cloud_headroom(x+cloud_mul(y-x,cloud_mix(127)));
                protected_peak=max(protected_peak,std::abs(out));
                assert(std::abs(out)+8192<=32767);
            }
        }
        assert(changes>0);
        std::printf("PASS mode %d direct 44.1k random rails / live switches / drain 180 s peak %d, no wide-oracle mismatches\n",mode,protected_peak);
    }
}
int main(int argc,char **argv){
    if(argc==1){check();return 0;}
    assert(argc==4);
    int mode=std::atoi(argv[1]),time=cloud_time(std::atoi(argv[2])),lp=native_pole[std::atoi(argv[3])];
    assert(mode>=1 && mode<=3);
    init(mode,time,lp);
    Oracle ref;
    int16_t x;
    while(std::fread(&x,2,1,stdin)==1){
        auto v=native_tick(&bus,&bank,x,time,lp);
        auto w=ref.tick(x,mode,time,lp,bus.core.smear,bus.core.tank);
        if(mode!=3)assert(w.l==v.l && w.r==v.r);
        assert(std::fwrite(&w,sizeof w,1,stdout)==1);
    }
}
