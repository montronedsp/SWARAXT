// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Tuning/PublishedTuning.h"
#include "Tuning/ScalePitch.h"
#include "desktop.hpp"
#include "sequence.h"
#include "performance.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include <string>
using namespace swaraxt;
static unsigned packed(Cell c){
    return SequenceSnapshot::pack(c.note|(c.event==SEQ_REST?0:128),c.velocity|c.cc|(c.event==SEQ_TIE?128:0));
}
static void check(const SequenceSnapshot& s,const Pattern& p,const PitchLane& lane){
    assert(p.length==s.length && p.rotation==s.rotation && p.groove==s.grooveTemplate);
    assert(p.rhythm==s.arpPattern && lane.type==s.pitchMode);
    assert(lane.ready==(s.freePitchReady|2*s.scaleReady));
    for(int j=0;j<16;j++){
        assert(packed(p.cell[j])==s.steps[j]);
        assert(lane.cv[j]==s.freePitch[j] && lane.degree[j]==s.scaleDegree[j]);
    }
}
int main(int argc,char **argv){
    assert(argc==SCALE_COUNT+1);
    Pattern init=INIT_PATTERN;
    check({},init,{});
    std::printf("PASS SWARA XT SequenceSnapshot defaults");
    for(Cell c:init.cell)std::printf(" %04x",packed(c));
    std::puts("");
    unsigned passes=0,total=0;
    for(int i=0;i<SCALE_COUNT;i++){
        std::string arg=argv[i+1];
        std::ifstream input(arg.substr(0,arg.find('|')));
        assert(input);
        std::string text((std::istreambuf_iterator<char>(input)),{});
        tuning::TuningSnapshot snap; tuning::ParseError error;
        assert(tuning::parseScalaAndKeyboard(text.c_str(),nullptr,snap,error));
        std::vector<uint8_t> bytes;
        assert(tuning::writeTuningTable(snap,bytes,error) && tuning::readTuningTable(bytes.data(),bytes.size(),snap,error));
        tuning::PublishedTuning t;assert(t.fillFrom(snap));
        Ref::ScaleRandomView view;
        view.degreeCount=t.degreeCount;view.formalPeriod=t.formalPeriod;view.periodCents=t.periodCents;
        std::copy_n(t.degreeCents,t.degreeCount,view.degreeCents);
        PitchLane lane={};lane.tuning=i;
        for(int u=0;u<=127*1024;u++){
            lane.type=QUANT_PITCH;lane.cv[0]=u;
            auto quant=resolve_pitch(&lane,0,0,0);
            auto choice=t.quantizeHz(FreeCvPitch::hzFromUnits(u));
            assert(choice.valid && quant.word==ScalePitch::toVoicePitchFromHz(choice.hz));
            assert(quant.midi==ScalePitch::nearestMidiNote(choice.hz));
            lane.type=LINEAR_PITCH;assert(resolve_pitch(&lane,0,0,0).word==FreeCvPitch::toVoicePitch(u));total++;
        }
        lane.type=SCALE_PITCH;
        for(int degree=-512;degree<=512;degree++)for(int k:{0,1,48,60,61,72,127}){
            lane.degree[0]=degree;
            assert(resolve_pitch(&lane,0,0,k).word==ScalePitch::toVoicePitchFromHz(t.hzForDegree(degree+t.transpositionDegrees(k))));
        }
        for(int type=0;type<4;type++)for(int trial=0;trial<64;trial++)for(int kind=0;kind<5;kind++){
            Ref ref;
            Pattern p=INIT_PATTERN;lane={};lane.tuning=i;
            ref.state.rotation=p.rotation=trial&15;
            ref.state.length=p.length=1+(trial*7+trial/16)%16;
            int n=(trial%4==0)?0:(trial%4==1)?127:trial+30;
            p.cell[0].note=n;ref.state.steps[0]=packed(p.cell[0]);
            choose_pitch(&lane,&p,type);ref.setPitchMode(type,t.midiDegree,t.midiMapped);check(ref.state,p,lane);
            int lo=trial==0?0:trial==1?-48:-(trial*11)%49;
            int hi=trial==0?0:trial==1?48:(trial*31)%49;
            int64_t seed=(0xfdb97531abcduLL+(trial+1)*0x5deece66duLL+kind*733+i)&0xffffffffffffLL;
            juce::Random rng{seed};
            EditRandom edit{uint16_t(seed),uint16_t(seed>>16),uint16_t(seed>>32)};
            for(int repeat=0;repeat<3;repeat++){
                ref.randomize(Ref::Randomize(kind),rng,{lo,hi},Ref::RandomizationType::type1,&view);
                random_pattern(&p,&lane,&edit,kind,lo,hi);
                check(ref.state,p,lane);
                assert(rng.seed==(edit.a|(int64_t(edit.b)<<16)|(int64_t(edit.c)<<32)));passes++;
            }
        }
    }
    std::printf("PASS %u desktop random edits including final RNG state, %d tunings, %u linear + quantized coordinates, %d degree/transposition checks\n",passes,SCALE_COUNT,total,SCALE_COUNT*1025*7);
}
