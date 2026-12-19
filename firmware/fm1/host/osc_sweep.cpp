// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "avrlib_hd/oscillator.h"
#include "shruthi/resources.h"
#include "pair.hpp"
using namespace avrlib_hd;

int main(){
    fm02::Pair port;
    port.init();
    Random rng;
    OscillatorTables t{reinterpret_cast<const uint8_t* const*>(shruthi::waveform_table),
        shruthi::wav_res_sine,shruthi::wav_res_waves,shruthi::wav_res_wavetables,
        shruthi::lut_res_fm_frequency_ratios,shruthi::wav_res_vowel_data,
        shruthi::wav_res_formant_sine,shruthi::wav_res_formant_square,shruthi::wav_res_bandlimited_triangle_0};
    uint8_t user[8*129];
    std::memcpy(user,t.waves,sizeof user);
    HdOscillator ref[2];
    for(auto& o:ref){o.set_random(&rng);o.set_tables(t);o.set_user_wavetable(user);}
    uint8_t wraps[2][40]{}, zeros[40]{};
    int counts[35]{};
    for(int model=0;model<35;model++)for(int k=0;k<1024;k++){
        if(k%67==0){port.strike();ref[0].Reset();ref[1].Reset();}
        for(int i=0;i<2;++i){
            const int shape=i && k>=512?(model+1+k%34)%35:model;
            const int param=(k+i*31)&127;
            const int range=(k*7+i*19)%97-48;
            const int note=12+(k*13+i*19)%116;
            const uint32_t inc=1+(k*13537u+i*177187u)%5400000u;
            const bool sync=(k&2)!=0;
            port.render(i,shape,note,param,range,inc,sync);
            auto& o=ref[i];
            o.set_parameter(param);
            o.set_secondary_parameter((shape==10?(range< -24?-24:range>24?24:range):range)+24);
            float a[40];
            o.RenderNaiveFull(shape,note,inc,40,a,i && sync?wraps[0]:zeros,wraps[i]);
            if(o.phase()!=port.osc[i].phase() || std::memcmp(i?port.slave_wrap:port.sync,wraps[i],40))return 2;
            for(int j=0;j<40;j++)if(a[j]*128+128!=port.raw[i][j]){
                std::fprintf(stderr,"shape %d k%d osc%d sample%d\n",shape,k,i,j);return 3;
            }
            counts[shape]+=40;
        }
        if(port.random.GetByte()!=rng.GetByte())return 4;
    }
    for(int s=0;s<35;s++)std::printf("shape=%02d samples=%d byte/phase/wrap PASS\n",s,counts[s]);
}
