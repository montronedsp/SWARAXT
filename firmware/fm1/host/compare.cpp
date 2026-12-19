// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <string>
#include "avrlib/random.h"
#include "shruthi/audio_out.h"
#include "shruthi/midi_dispatcher.h"
#include "shruthi/part.h"
#include "shruthi/storage.h"
#include "shruthi/voice.h"
namespace fm {
#include "../device/mono.h"
}
int main() {
    unsigned samples=0, controls=0, bad=0, gain=0;
    for(int note=0;note<128;note++) for(int param:{0,1,32,64,96,127}) {
        shruthi::HostAudioRing ring(avrlib_hd::SynthesisRenderer::original);
        shruthi::Part part;
        avrlib::Random random;
        shruthi::MidiDispatcher midi;
        shruthi::Storage storage;
        random.Seed(0x21);
        ring.Init();
        part.Init(ring,random,midi,storage);
        ring.Init();
        auto& p=*part.mutable_patch();
        p.osc[0].shape=1;
        p.osc[0].parameter=param;
        p.osc[1].shape=0;
        p.mix_balance=p.mix_noise=p.mix_sub_osc=0;
        for(auto& row:p.modulation_matrix.modulation)
            if(row.destination!=shruthi::MOD_DST_VCA) row.amount=0;
        part.Touch(false);
        using namespace fm;
        mono=Mono{SW_DEFAULTS,{0},{0},0,0};
        SwControls &c=mono.patch;
        SwVoice v=SW_INIT;
        c.timbre=param;
        for(int b=0;b<180;b++){
            if(b==8 || b==70) {
                c.velocity=b==8?100:1+(note*17)%127;
                part.NoteOn(0,note,c.velocity);
                play(note,c.velocity);
            }
            if(b==60 || b==92){part.NoteOff(0,note);stop(note);}
            part.ProcessBlock();
            float raw[40];
            if(ring.readBlockRaw(raw,40)!=40)std::abort();
            sw_control(&v,&c,0);
            controls++;
            if(v.vca!=part.voice().vca() && ++gain<6)
                std::printf("gain n%d p%d b%d ref%d got%d\n",note,param,b,part.voice().vca(),v.vca);
            for(int i=0;i<40;i++){
                int x=sw_raw(&v);
                samples++;
                if(raw[i]*128!=x && ++bad<10)
                    std::printf("raw n%d p%d b%d i%d ref%g got%d phase%u step%u\n",note,param,b,i,raw[i]*128,x,v.phase,v.step);
            }
        }
    }
    std::printf("SWARA Part retrigger sweep: %u/%u sample differences, %u/%u VCA differences\n",bad,samples,gain,controls);
    return bad||gain;
}
