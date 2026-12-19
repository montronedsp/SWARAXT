// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent full HdVoice original renderer with its own desktop ROM and state.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cstdint>
#include "avrlib_hd/voice.h"
#include "shruthi/resources.h"
#include "dual.h"

struct Authority {
    avrlib_hd::Random random;
    avrlib_hd::HdVoice voice;
    avrlib_hd::HdVoicePatch patch;
    avrlib_hd::HdVoiceTables tables{shruthi::lut_res_oscillator_increments,
        shruthi::lut_res_env_portamento_increments,shruthi::wav_res_distortion};
    Authority(){
        using namespace avrlib_hd;
        OscillatorTables osc{shruthi::waveform_table,shruthi::wav_res_sine,shruthi::wav_res_waves,
            shruthi::wav_res_wavetables,shruthi::lut_res_fm_frequency_ratios,shruthi::wav_res_vowel_data,
            shruthi::wav_res_formant_sine,shruthi::wav_res_formant_square,shruthi::wav_res_bandlimited_triangle_0};
        random.Seed(0x21);
        voice.Init(&random);
        voice.set_tables(&tables);
        voice.set_envelope_tables({shruthi::lut_res_env_portamento_increments,shruthi::wav_res_env_expo});
        for(int i=0;i<2;++i)voice.mutable_oscillator(i)->set_tables(osc);
        voice.set_user_wavetable(shruthi::wav_res_waves,HdOscillator::kUserWavetableSize);
        patch.mod[8]={63,kModSourceEnv2,kModDestVca};
        patch.mod[9]={16,kModSourceVelocity,kModDestVca};
    }
    void run(const SwControls& c,const DualPatch& p,int bend,bool on,bool off) {
        patch.osc[0]={p.shape[0],c.timbre,c.range,p.op};
        // F01-D clamps a sub-MIDI saw to pitch word zero. Drive the
        // reference lane to that endpoint without changing oscillator 2.
        int base=p.op==9 && p.bass?p.bass:c.note;
        patch.mod[0]={};
        if(p.shape[0]==1 && c.range>=-24 && (base+c.range)*128+bend<0){
            patch.osc[0].range=-base;
            patch.mod[0]={static_cast<int8_t>(-bend),avrlib_hd::kModSourceValue4,avrlib_hd::kModDestVco1};
        }
        patch.osc[1]={p.shape[1],p.second,p.range2,p.detune};
        patch.mix_balance=p.balance>>1;
        patch.mix_sub_osc=p.sub>>1;
        patch.mix_noise=p.noise>>1;
        patch.mix_sub_osc_shape=p.subshape;
        patch.env[1]={c.attack,c.decay,c.sustain,c.release};
        voice.RefreshEnvelopeRates(patch);
        voice.set_bass_note(p.bass*128);
        voice.set_modulation_source(avrlib_hd::kModSourceSeq,p.mask*16);
        if(on)voice.NoteOn(c.note*128,c.velocity,0,true);
        if(off)voice.NoteOff();
        avrlib_hd::HdVoiceSystemSettings sys{};
        sys.master_tuning=bend;
        voice.ProcessBlock(patch,sys);
    }
};
static int ident,blockno;
static void check(const char *which,unsigned a,unsigned b,int i=-1) {
    if(a==b)return;
    std::fprintf(stderr,"case %d block %d %s at %d: SWARA %u vs port %u\n",ident,blockno,which,i,a,b);
    std::exit(1);
}
static unsigned total;
static void run(int id,FILE* output,FILE* pcm=nullptr) {
    DualAudio audio=DUAL_AUDIO_INIT;
    Authority ref;
    SwVoice v=SW_INIT;
    SwControls c=SW_DEFAULTS;
    DualPatch p=DUAL_INIT;
    dual_reset();
    ident=id;
    const bool cross=id>=60;
    if(id<35)p.shape[0]=id;
    else if(id<49){p.op=id-35;p.shape[1]=2;p.balance=70;p.sub=36;p.noise=18;}
    else if(id<60){p.subshape=id-49;p.sub=125;p.shape[0]=0;p.shape[1]=0;}
    else {p.op=(id-60)/35;p.shape[0]=(id-60)%35;}
    const int count=cross?256:1024;
    for(int k=0;k<count;k++){
        blockno=k;
        const int cycle=cross?32:128;
        const bool on=k%cycle==0,off=k%cycle==cycle-18;
        if(on){
            ++c.strike;c.gate=1;
            c.note=cross?1+(id+13*(k/cycle))%127:36+7*(k/cycle);
            c.velocity=cross?1+(k+id)%127:100;
        }
        if(off)c.gate=0;
        int bend=0;
        if(cross){
            c.timbre=(k+id)&127;p.second=(k*7+id)&127;
            c.range=(k*3+id)%97-48;p.range2=(k+id*3)%97-48;
            p.shape[1]=(id+k/7)%35;
            p.detune=(k*13+id)%128;
            p.balance=(k*5+id)&127;p.sub=(k+id*9)&127;p.noise=(k*11+id)&127;
            p.subshape=(k/5+id)%11;p.mask=k%16;
            if(k==129 || k==193)p.shape[0]=(p.shape[0]+13)%35;
            p.bass=k%64>=32?12+id%36:0;
            bend=(k*19)%255-127;

        }else{
            c.timbre=k<128?32:(k&127);
            p.second=(127-k)&127;
            if(id>=35 && id<49){
                p.balance=(k*3)&127;p.bass=(k/128)%2?24:0;p.mask=(k/16)%16;
                if(k>=512){p.sub=k&127;p.noise=(k*7)&127;}
            }
        }
        if(pcm){
            // Render a separate pass through the actual device rate adapter.
            // End precisely at each 40th native sample, including the first
            // output frame before the first native clock edge.
            int native=0;
            do {
                native+=(v.clock+20000>=22491);
                const int16_t sample=static_cast<int16_t>(dual_frame(&v,&c,&p,bend,&audio));
                if(std::fwrite(&sample,2,1,pcm)!=1)std::abort();
            }while(native<40);
            continue;
        }
        ref.run(c,p,bend,on,off);
        uint8_t bytes[40];
        dual_block(&v,&c,&p,bend,bytes);
        auto& a=ref.voice;
        check("gain",a.modulation_destination(avrlib_hd::kModDestVca),v.vca);
        for(int i=0;i<2;i++)check("phase",a.oscillator(i)->phase(),dual_phase(i),i);
        for(int i=0;i<40;i++){
            check("osc1",a.osc1_buffer()[i],dual_lane(0)[i],i);
            check("osc2",a.osc2_buffer()[i],dual_lane(1)[i],i);
            check("sync",a.sync_state_buffer()[i],dual_wrap()[i],i);
            check("mix",a.output_buffer()[i],bytes[i],i);
        }
        if(!cross){
            if(std::fputc(v.vca,output)<0 || std::fwrite(a.output_buffer(),1,40,output)!=40 ||
               std::fwrite(bytes,1,40,output)!=40)std::abort();
        }
        total+=40;
    }
}
int main(int argc,char** argv){
    if(argc!=2 && argc!=3)return 2;
    FILE* f=std::fopen(argv[1],"wb");
    if(!f)return 3;
    for(int id=0;id<60+14*35;id++)run(id,f);
    if(std::fclose(f))return 4;
    if(argc==3){
        FILE* pcm=std::fopen(argv[2],"wb");
        if(!pcm)return 5;
        for(int id=0;id<60;id++)run(id,nullptr,pcm);
        if(std::fclose(pcm))return 6;
    }
    std::printf("PASS 35 shapes, 14 operators, 11 sub/transient and 490 interaction cases: %u frames, both lanes, phase, sync, VCA and mixed bytes\n",total);
}
