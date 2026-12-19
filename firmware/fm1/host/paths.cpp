// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Same Part and isolated routing as capture.cpp. Timings exclude IO and setup.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include "avrlib/random.h"
#include "shruthi/audio_out.h"
#include "shruthi/midi_dispatcher.h"
#include "shruthi/part.h"
#include "shruthi/storage.h"
#include "shruthi/voice.h"
using Renderer = avrlib_hd::SynthesisRenderer;
static double run(Renderer mode, int shape, int param, float *probe) {
    shruthi::HostAudioRing ring(mode);
    shruthi::Part part;
    avrlib::Random random;
    shruthi::MidiDispatcher midi;
    shruthi::Storage storage;
    random.Seed(0x21);
    ring.Init();
    part.Init(ring, random, midi, storage);
    ring.Init();
    auto& p = *part.mutable_patch();
    p.osc[0].shape = shape;
    p.osc[0].parameter = param;
    p.osc[1].shape = 0;
    p.mix_balance = p.mix_noise = p.mix_sub_osc = 0;
    for (auto& route : p.modulation_matrix.modulation)
        if (route.destination != shruthi::MOD_DST_VCA) route.amount = 0;
    part.Touch(false);
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    for (int i=0; i<5000; ++i) {
        if (i==8) part.NoteOn(0, 57, 100);
        part.ProcessBlock();
        if (ring.readBlockRaw(probe+40*(i%100),40)!=40) std::abort();
    }
    return std::chrono::duration<double,std::nano>(Clock::now()-start).count()/200000;
}
int main() {
    std::puts("renderer,shape,param,median_host_ns_per_sample,peak,dc,rms_delta_from_param0");
    for (auto mode : {Renderer::original,Renderer::hd}) for(int shape : {1,2,3}){
        float base[4000], probe[4000];
        for (int param : {0,64,127}) {
            double times[7], peak=0,dc=0,d=0;
            for (double &t:times) t=run(mode,shape,param,probe);
            std::sort(times,times+7);
            for (int j=0;j<4000;j++){
                if (!param) base[j]=probe[j];
                if(!std::isfinite(probe[j]))std::abort();
                peak=std::max(peak,std::abs(double(probe[j])));
                dc+=probe[j]; d+=std::pow(probe[j]-base[j],2);
            }
            if(peak==0 || (param && d==0))std::abort();
            std::printf("%s,%d,%d,%.3f,%.6f,%.6f,%.6f\n",mode==Renderer::hd?"hd":"original",
                        shape,param,times[3],peak,dc/4000,std::sqrt(d/4000));
        }
    }
}
