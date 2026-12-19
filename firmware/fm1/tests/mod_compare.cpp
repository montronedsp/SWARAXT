// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent desktop Classic and HdVoice implementations, linked to SWARA ROM.
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <cassert>
#include "avrlib_hd/voice.h"
#include "avrlib_hd/lfo.h"
#include "shruthi/lfo.h"
#include "dual.cpp"
#ifdef SWARA_F06
#include "records.h"
#include "factory_bank.h"
#endif

static int id,block;
#ifdef SWARA_F08
static bool test_fx;
#endif
static void check(const char *field,int expected,int actual,int n=-1){
    if(expected==actual)return;
    std::fprintf(stderr,"case %d tick %d %s[%d] desktop %d device %d\n",id,block,field,n,expected,actual);
    std::exit(1);
}
static uint8_t steps[]={0,0,0,0,15,15,15,15,12,12,12,12,4,4,4,4};

static void classic(){
    shruthi::SequencerSettings seq{};
    seq.pattern_size=16;
    for(int i=0;i<16;++i)seq.steps[i].set_controller(steps[i]);
    unsigned ticks=0;
    for(id=0;id<21*4;++id){
        fm02::Random rng;
        avrlib::Random oracle;
        shruthi::Lfo l;
        l.Init(&oracle);
        fm02::HdLfo f;
        f.Init(&rng);
        f.set_tables({::lut_res_env_portamento_increments,fm02::wav_res_waves});
        for(block=0;block<32768;++block){
            int attack=block>>8;
            uint16_t speed=shruthi::lut_res_lfo_increments[(block/45+id)%128];
            check("rate",speed,fm02::lut_res_lfo_increments[(block/45+id)%128]);
            l.Update(id/4,speed,attack,id%4);
            f.Update(id/4,speed,attack,id%4);
            if(block%256==0){l.Trigger();f.Trigger();}
            check("LFO",l.Render(seq),f.RenderNaiveByte(steps,16));
            check("wrap",l.triggered(),f.triggered());
            check("phase",l.phase_for_tests(),f.phase_for_tests());
            check("random",oracle.state(),rng.state());
            ++ticks;
        }
    }
    std::printf("PASS Classic LFO 21 waves x 4 modes, all rates and fades, %u ticks\n",ticks);
    ticks=0;
    for(id=0;id<128;++id){
        fm02::HdEnvelope f;
        shruthi::Envelope e;
        e.Init();e.Trigger(shruthi::DEAD);
        f.set_tables({::lut_res_env_portamento_increments,::wav_res_env_expo});
        f.Init();f.Trigger(fm02::kEnvelopeDead);
        for(block=0;block<32768;++block){
            int k=block/4096,a=(id+k*9)&127,d=(id*11+k)&127,s=(id*3+k)&127,r=(127-id+k)&127;
            e.Update(a,d,s,r);f.Update(a,d,s,r);
            if(block%4096==0 || block%4096==71){e.Trigger(0);f.Trigger(0);}
            if(block%4096==2400){e.Trigger(3);f.Trigger(3);}
            check("ADSR",e.Render(),f.RenderNaiveByte());
            check("stage",e.stage(),f.stage());
            check("value",e.value(),f.value());
            ++ticks;
        }
    }
    std::printf("PASS Classic ADSR all parameter codes, changes, interrupted attacks and tails, %u ticks\n",ticks);
    for(int bpm10=400;bpm10<=2400;bpm10++)for(int j=0;j<24;j++){
        ModLfo l{};
        l.sync=j<8;l.rate=j<8?80:j-8;l.division=j&7;
        double beats=l.sync?std::ldexp(0.125,j):(l.rate+1)*0.25;
        check("tempo",std::lround(65536.*40.*bpm10/((20000000./510.)*600.*beats)),mod_increment(&l,bpm10));
    }
    std::puts("PASS 48024 beat increments vs rounded SWARA tempo formula");
}
static void run(){
    using namespace avrlib_hd;
    avrlib_hd::Random random;
    HdVoice voice;
    HdVoicePatch patch{};
    HdVoiceTables tables{shruthi::lut_res_oscillator_increments,shruthi::lut_res_env_portamento_increments,shruthi::wav_res_distortion};
    OscillatorTables osc{shruthi::waveform_table,shruthi::wav_res_sine,shruthi::wav_res_waves,
            shruthi::wav_res_wavetables,shruthi::lut_res_fm_frequency_ratios,shruthi::wav_res_vowel_data,
            shruthi::wav_res_formant_sine,shruthi::wav_res_formant_square,shruthi::wav_res_bandlimited_triangle_0};
    voice.Init(&random);voice.set_tables(&tables);
    voice.set_envelope_tables({shruthi::lut_res_env_portamento_increments,shruthi::wav_res_env_expo});
    for(int i=0;i<2;++i)voice.mutable_oscillator(i)->set_tables(osc);
    voice.set_user_wavetable(shruthi::wav_res_waves,HdOscillator::kUserWavetableSize);
    HdLfo lfo[2];
    for(auto& l:lfo){
        l.Init(&random);
        l.set_tables({shruthi::lut_res_env_portamento_increments,shruthi::wav_res_waves});
    }
    SwVoice v=SW_INIT;
    SwControls c=SW_DEFAULTS;
    DualPatch p=DUAL_INIT;
    ModPatch& m=p.motion;
    dual_reset();
    int rate[2]={32,32};
    p.shape[0]=1+id%34;p.shape[1]=1+(id*3)%34;p.op=id%14;
    p.balance=57;p.sub=39;p.noise=7;p.subshape=id%11;
    m.depth_env=id%64;m.depth_lfo=(id*3)%64;
    c.timbre=74;c.attack=4;c.decay=15;
    for(int i=0;i<2;i++){
        auto& l=m.lfo[i];
        l.wave=(id+i*5)%21;l.mode=(id/21+i)%4;l.attack=id%32;
        l.rate=80+(id+i*7)%48;
        m.increment[i]=0;
    }
    const int src[]={0,1,2,6,7,8,9,14,15,16,17,18,19,20,21,22,23,24,25,28,29,30,31};
    const int dest[]={0,1,2,3,4,5,6,7,8,9,10,11,14,15,16,17,18,19,20,21,22,23,24,25,26};
    for(int i=0;i<12;i++){
        if(i==8 || i==9)continue;
        m.mod[i]={static_cast<int8_t>((id*17+13*i)%127-63),
            static_cast<uint8_t>(src[(id+3*i)%23]),static_cast<uint8_t>(dest[(id+7*i)%25])};
    }
#ifdef SWARA_F06
    const Sound *factory=id>=575?&programs[id-575].sound:nullptr;
    if(factory){
        auto& f=*factory;
        p.shape[0]=f.shape[0];p.shape[1]=f.shape[1];p.op=f.op;
        c.timbre=f.tmb[0];p.second=f.tmb[1];c.range=f.range[0];p.range2=f.range[1];p.detune=f.detune;
        p.balance=f.balance;p.sub=f.sub;p.subshape=f.subshape;p.noise=f.noise;p.mask=f.mask;
        c.attack=f.amp[0];c.decay=f.amp[1];c.sustain=f.amp[2];c.release=f.amp[3];
        std::copy_n(f.env,4,m.env1);std::copy_n(f.route,12,m.mod);
        m.depth_env=f.depth_env;m.depth_lfo=f.depth_lfo;
        for(int i=0;i<2;++i){
            m.lfo[i]=f.lfo[i];
            m.increment[i]=mod_increment(&m.lfo[i],1200);
        }
    }
#endif
#ifdef SWARA_F08
    if(test_fx){
        m.fx.on=1;
        m.mod[0].destination=kModDestCv1;
        m.mod[1].destination=kModDestCv2;
    }
#endif
    m.routed=mod_routing(&m);
    for(block=0;block<256;block++){
        bool strike=block%83==0;
        if(strike){++c.strike;c.gate=1;c.note=50+(block+id)%29;c.velocity=1+(id+block)%127;}
        m.cut=(id+7*block)%255;m.res=(id+block)%64;m.bend=(block*11)&255;
        m.wheel=(block*2)&254;m.pressure=(block*6)&254;
        p.mask=block%16;
#ifdef SWARA_F06
        if(factory){m.cut=factory->cut;m.res=factory->res;p.mask=factory->mask;}
#endif
        for(int i=0;i<4;i++)m.cc[i]=(block*(2+i*2))&254;
        patch.filter_cutoff=(m.cut+1)>>1;patch.filter_resonance=m.res;
        patch.filter_env=m.depth_env;patch.filter_lfo=m.depth_lfo;
        patch.osc[0]={p.shape[0],c.timbre,c.range,p.op};
        patch.osc[1]={p.shape[1],p.second,p.range2,p.detune};
        patch.mix_balance=p.balance>>1;patch.mix_sub_osc=p.sub>>1;patch.mix_noise=p.noise>>1;
        patch.mix_sub_osc_shape=p.subshape;
        patch.env[0]={m.env1[0],m.env1[1],m.env1[2],m.env1[3]};patch.env[1]={c.attack,c.decay,c.sustain,c.release};
        if(!block)voice.RefreshEnvelopeRates(patch);
        for(int i=0;i<12;++i){
            auto& row=m.mod[i];
            patch.mod[i]={row.amount,row.source,row.destination};
        }
        if(strike)voice.NoteOn(c.note*128,c.velocity,0,true);
        voice.ControlChange(1,m.wheel/2);voice.Aftertouch(m.pressure/2);voice.PitchBend(m.bend*64);
        const int cc[]={16,17,2,4};
        for(int i=0;i<4;i++)voice.ControlChange(cc[i],m.cc[i]/2);
        voice.set_modulation_source(kModSourceSeq,p.mask*16);
        for(int i=0;i<2;++i){
            auto& l=m.lfo[i];
            const int r=std::clamp(l.rate+rate[i]-32,0,127);
            const double beats=l.sync?std::ldexp(0.125,l.division):(l.rate+1)*0.25;
            const auto speed=l.sync || l.rate<16?std::lround(65536.*40.*2./((20000000./510.)*beats)):
                shruthi::lut_res_lfo_increments[r];
            lfo[i].Update(l.wave,speed,l.attack,l.mode);
            if(strike)lfo[i].Trigger();
            voice.set_modulation_source(i,lfo[i].RenderNaiveByte(steps,16));
            if(block)rate[i]=voice.modulation_destination(kModDestLfo1+i);
            if(l.mode==2 && lfo[i].triggered())voice.TriggerEnvelope(i,0);
        }
        voice.set_modulation_source(kModSourceNoise,random.state_msb());
        HdVoiceSystemSettings system{};
#ifdef SWARA_F08
        if(m.fx.on){
            system.expansion_filter_board=kFilterBoardDsp;
            patch.filter_cutoff_2=m.fx.x=(block+id)&127;
            patch.filter_resonance_2=m.fx.y=(block*11+id)&63;
        }
#endif
        voice.ProcessBlock(patch,system);
        uint8_t bytes[40];
        dual_block(&v,&c,&p,0,bytes);
        auto& a=fm02::engine.motion;
        for(int i=0;i<32;i++)check("source",voice.modulation_source(i),a.modulation_sources_[i],i);
        for(int i=0;i<27;i++)check("dest14",voice.debug_destination14(i),a.dst_[i],i);
#ifdef SWARA_F08
        check("FX1",voice.modulation_destination(kModDestCv1),v.fx1);
        check("FX2",voice.modulation_destination(kModDestCv2),v.fx2);
#endif
        check("VCA",voice.modulation_destination(kModDestVca),v.vca);
        check("cutoff",std::max(0,(voice.filter_cutoff14()>>6)-(m.cut&1)),v.mod_cut);
        check("resonance",voice.modulation_destination(kModDestFilterResonance),v.mod_res);
        check("RNG",random.state(),fm02::engine.pair.random.state());
        for(int i=0;i<40;i++)check("mixed sample",voice.output_buffer()[i],bytes[i],i);
    }
}
int main(){
    classic();
    for(id=0;id<575;id++)run();
    std::puts("PASS HdVoice 575 routed patches, 147200 control blocks, 5888000 mixed bytes, 32 sources, 27 destinations and VCA/CV");
#ifdef SWARA_F06
    for(id=575;id<575+FACTORY_COUNT;id++)run();
    std::puts("PASS 57 factory patches vs SWARA HdVoice, 14592 blocks and 583680 mixed bytes, matrix, RNG and CV");
#ifdef SWARA_F08
    test_fx=true;
    for(id=0;id<575;id++)run();
    std::puts("PASS 147200 additional HdVoice blocks with both FX destinations routed and both panel domains swept");
#endif
#endif
}
