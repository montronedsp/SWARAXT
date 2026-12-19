// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Engine/Filter/SwaraXtFilter.h"
#include "classic.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <array>

constexpr double rate=20000000./510;
class Match {
    swaraxt::SwaraXtFilter eco,normal;
    Classic board{};
    FILE* file;
    int previous=-1;
    bool both;
public:
    Match(FILE* stream,bool full):file(stream),both(full){
        eco.setQuality(swaraxt::FilterQuality::eco);
        eco.prepare(rate);
        normal.prepare(rate);
        assert(eco.oversamplingFactor()==2 && eco.solverIterationLimit()==4 &&
               normal.oversamplingFactor()==4 && eco.latencySamples()==256);
    }
    void sample(int32_t x,BoardCv cv){
        int key=cv.cutoff*256+cv.resonance;
        if(key!=previous){
            swaraxt::SwaraXtFilterParams p;
            p.boardCutoffCvVolts=cv.cutoff*5./255;
            p.resonance=cv.resonance/255.f;
            p.drive=1;
            eco.setParams(p);
            if(both)normal.setParams(p);
            previous=key;
        }
        float input=x/float(FQ),v=cv.vca/255.f;
        float a=eco.processInstrumentSample(input,v);
        float b=classic_process(&board,x,cv)/float(FQ);
        float c=both?normal.processInstrumentSample(input,v):0;
        assert(std::isfinite(a) && std::isfinite(b) && std::abs(b)<3.99f);
        float row[3]={a,b,c};
        assert(std::fwrite(row,sizeof(float),both?3:2,file)==(both?3u:2u));
    }
};
static void upper(const char *path){
    FILE *extra=std::fopen(path,"wb");
    assert(extra);
    // Additional matched Eco trials for the field report, the
    // changeover in prediction strategy and the top of the CV range.
    for(int cut:{200,216,222,223,224,230,240,250,255})
        for(int r:{9,24,25,40,52,63}){
            Match m(extra,false);
            for(int i=0;i<48000;++i){
                int32_t x=i<8192?(int(i*969u%65536)-32768)*223:0;
                m.sample(x,{uint8_t(cut),uint8_t(4*r),240});
            }
        }
    assert(std::fclose(extra)==0);
}
int main(int argc,char**argv){
    classic_prepare();
    if(argc==2){upper(argv[1]);return 0;}
    if(argc!=3 && argc!=4)return 1;
    FILE *source=std::fopen(argv[1],"rb"),*f=std::fopen(argv[2],"wb");
    assert(f && source);
    int which[]={1,2,3,5,9,10,14,19,21,23,24,35,36,37,43,48};
    for(int id:which){
        Match m(f,true);
        assert(!std::fseek(source,id*1024*81,SEEK_SET));
        for(int k=0;k<1024;k++){
            uint8_t bytes[81];
            assert(std::fread(bytes,1,81,source)==81);
            int c=std::clamp(170+2*(36+7*(k/128)-64),0,255);
            uint8_t res=uint8_t(4*(8+5*(k/128)));
            for(int j=0;j<40;j++)m.sample((int(bytes[1+j])-128)*(FQ/128),{uint8_t(c),res,bytes[0]});
        }
    }
    for(int id=0;id<8;id++){
        Match m(f,true);
        for(int k=0;k<65536;k++){
            int32_t x=std::lround((FQ>>3)*std::sin(2*swaraxt::kPi*220*k/rate));
            BoardCv cv{176,48,240};
            if(id<4)x*=1<<id;
            if(id==4)x=FQ/2;
            if(id==5){x=k==0?FQ:0;cv.resonance=0;}
            if(id==6){cv.cutoff=(k/40*13)&255;cv.resonance=(k/40*7)&127;cv.vca=(k/40*11)&255;}
            if(id==7){cv.cutoff=k<28000?0:255;cv.resonance=252;if(k>=48000)cv.vca=0;}
            m.sample(x,cv);
        }
    }
    // A finite excitation followed by a full second of undriven response.
    for(int cutoff:{96,160,216})for(int r=36;r<=63;r++){
        Match m(f,false);
        for(int k=0;k<48000;k++){
            int32_t x=k<4000?int32_t(FQ*.6*std::sin(2*swaraxt::kPi*123*k/rate)):0;
            m.sample(x,{uint8_t(cutoff),uint8_t(4*r),255});
        }
    }
    assert(std::fclose(f)==0);
    if(argc==4)upper(argv[3]);
    std::fclose(source);
    std::puts("PASS produced 16 musical cases, 8 drive and transition probes, 84 decay probes");
}
