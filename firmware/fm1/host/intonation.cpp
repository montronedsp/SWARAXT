// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Compile the desktop tables locally. No tuning search or floating point in the ISR.
#include "Tuning/PublishedTuning.h"
#include "Tuning/ScalePitch.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <array>
using namespace swaraxt;
int main(int argc,char **argv){
    assert(argc==38);
    std::puts("// SWARA XT built-in tunings. Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once");
    std::puts("typedef struct {uint32_t start;uint16_t pitch;uint8_t note;} CvRange;");
    std::puts("typedef struct {const char *name;const CvRange *cv;const uint16_t *degrees;int low,high,count;int16_t lower[49],upper[49];} ScaleRom;");
    std::vector<std::string> descriptors;
    std::array<int,128> mapping{};
    unsigned ranges=0;
    for(int i=0;i<argc-1;i++){
        std::string arg=argv[i+1];
        std::ifstream input(arg.substr(0,arg.find('|')));
        assert(input);
        std::string text((std::istreambuf_iterator<char>(input)),{});
        tuning::TuningSnapshot snap; tuning::ParseError error;
        assert(tuning::parseScalaAndKeyboard(text.c_str(),nullptr,snap,error));
        std::vector<uint8_t> bytes;
        assert(tuning::writeTuningTable(snap,bytes,error));
        assert(tuning::readTuningTable(bytes.data(),bytes.size(),snap,error));
        tuning::PublishedTuning t;assert(t.fillFrom(snap));
        for(int n=0;n<128;n++){
            int d=t.midiMapped[n]?t.midiDegree[n]:0;
            if(!i)mapping[n]=d;
            assert(mapping[n]==d && t.transpositionDegrees(n)==d);
        }
        auto pitch=[&](int degree){return ScalePitch::toVoicePitchFromHz(t.hzForDegree(degree));};
        int lo=-572,hi=579;
        while(lo<0 && pitch(lo+1)==pitch(lo))lo++;
        while(hi>0 && pitch(hi-1)==pitch(hi))hi--;
        std::printf("static const uint16_t deg%d[]={",i);
        for(int j=lo;j<=hi;j++)std::printf("%d,",pitch(j));
        std::printf("};\nstatic const CvRange cv%d[]={\n",i);
        int last=-1,external=-1,count=0;
        for(int u=0;u<=127*1024;u++){
            const auto chosen=t.quantizeHz(FreeCvPitch::hzFromUnits(u));assert(chosen.valid);
            int next=ScalePitch::toVoicePitchFromHz(chosen.hz),midi=ScalePitch::nearestMidiNote(chosen.hz);
            if(last==next && external==midi)continue;
            std::printf("{%d,%d,%d},",u,next,midi);
            if(!(count%8))std::puts("");
            last=next;external=midi;count++;
        }
        std::puts("};");ranges+=count;
        std::string row="{\""+arg.substr(arg.find('|')+1)+"\",cv"+std::to_string(i)+",deg"+std::to_string(i)+","
          +std::to_string(lo)+","+std::to_string(hi)+","+std::to_string(count);
        for(int dir:{-1,1}){
            row+=",{";
            for(int j=0;j<=48;j++){
                int edge=0;
                for(int d=1;d<=512;d++){
                    double cents=dir*(t.centsForDegree(dir*d)-t.centsForDegree(0));
                    if(cents-1.e-6<=100.*j){assert(edge==d-1);edge=d;}
                }
                row+=std::to_string(dir*edge)+",";
            }
            row+="}";
        }
        descriptors.push_back(row+"},");
    }
    std::puts("static const int8_t mapped_degrees[128]={");
    for(int n:mapping)std::printf("%d,",n);
    std::puts("};\nstatic const ScaleRom scales[]={");
    for(auto& d:descriptors)std::puts(d.c_str());
    std::puts("};\nenum { SCALE_COUNT=sizeof scales/sizeof *scales };");
    std::fprintf(stderr,"SWARA catalog %d tunings / %u CV boundaries / %d input coordinates\n",argc-1,ranges,(argc-1)*(127*1024+1));
}
