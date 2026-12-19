// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// SWARA HdVoice control scheduling and Part::UpdateLfoRate, adapted for FM-1.
#pragma once
#include "integer_mod.hpp"
namespace fm02 {
#include "lfo_table.h"
struct Motion : Matrix {
    HdEnvelope env[2]{};
    HdLfo lfo[2]{};
    uint8_t rate[2]{32,32},audio=0;
    bool configured=false,adsr_mod=false;

    void init(Random& random){
        for(int i=0;i<2;++i){
            env[i].set_tables({::lut_res_env_portamento_increments,::wav_res_env_expo});
            env[i].Init();
            env[i].Trigger(kEnvelopeDead);
            lfo[i].set_tables({::lut_res_env_portamento_increments,wav_res_waves});
            lfo[i].Init(&random);
        }
        auto s=modulation_sources_;
        s[kModSourceOffset]=255;
        for(int i=0;i<4;i++)s[kModSourceValue4+i]=4<<i;
    }

    static int limit7(int x){return x<0?0:x>127?127:x;}
    void update_env(int i,int attack){
        const auto d=dst_+kModDestAttack1+4*i;
        env[i].Update(limit7((d[0]>>7)-attack),d[1]>>7,d[2]>>7,d[3]>>7);
    }

    void control(SwVoice& v,const SwControls& c,const DualPatch& p,bool strike,Random& random){
        const ModPatch& m=p.motion;
        auto s=modulation_sources_;
        auto d=dst_;
        auto output=modulation_destinations_;
#ifndef SWARA_F05
        // The controller nibbles of Part::init_sequence. No transport or notes.
        static constexpr uint8_t step[]={0,0,0,0,15,15,15,15,12,12,12,12,4,4,4,4};
#endif
        const uint8_t amp[]={c.attack,c.decay,c.sustain,c.release};
        const bool mod_adsr=(m.routed&ROUTED_ADSR)!=0;
        for(int i=0;i<2;i++){
            const auto& l=m.lfo[i];
            const auto values=i?amp:m.env1;
            for(int j=0;j<4;j++)d[kModDestAttack1+4*i+j]=values[j]*128;
            // Keep latched stage speeds. Unmodulated edits apply immediately
            // to a new segment as on F03-D. Routed edits feed the next tick.
            if(!configured || !adsr_mod || !mod_adsr)update_env(i,0);
            if(strike && !disable_envelope_auto_retriggering_[i])env[i].Trigger(kEnvelopeAttack);
            if(!c.gate && v.gate)env[i].Trigger(kEnvelopeRelease);
            const uint16_t inc=m.increment[i]?m.increment[i]:
                lut_res_lfo_increments[limit7(l.rate+rate[i]-32)];
            lfo[i].Update(l.wave,inc,l.attack,l.mode);
            if(strike)lfo[i].Trigger();
#ifdef SWARA_F05
            s[i]=lfo[i].RenderNaiveByte(m.lane,m.length);
#else
            s[i]=lfo[i].RenderNaiveByte(step,16);
#endif
            // Part changes the free increment after rendering the current LFO.
            if(configured)rate[i]=output[kModDestLfo1+i];
            if(c.gate && l.mode==kLfoModeMaster && lfo[i].triggered())
                env[i].Trigger(kEnvelopeAttack);
            s[kModSourceEnv1+i]=env[i].RenderNaiveByte();
        }
        configured=true;
        adsr_mod=mod_adsr;
        s[kModSourceSeq]=p.mask<<4;
#ifdef SWARA_F05
        s[kModSourceSeq1]=m.seq1;
        s[kModSourceSeq2]=m.seq2;
        s[kModSourceStep]=m.hit;
#endif
        int noteWord=c.note*128;
#ifdef SWARA_F07
        if(m.pitchWord)noteWord=m.pitchWord;
#endif
        s[kModSourceNote]=noteWord>>6;
        s[kModSourceGate]=c.gate?255:0;
        s[kModSourceVelocity]=c.velocity*2;
        s[kModSourceAudio]=audio;
        s[kModSourceNoise]=random.state_msb();
        s[kModSourceWheel]=m.wheel;
        s[kModSourcePitchBend]=m.bend;
        s[kModSourceAftertouch]=m.pressure;
        for(int i=0;i<4;i++)s[kModSourceCcA+i]=m.cc[i];

        d[kModDestFilterCutoff]=((m.cut+1)>>1)*128;
        d[kModDestFilterResonance]=m.res*256;
        d[kModDestPwm1]=c.timbre*128;
        d[kModDestPwm2]=p.second*128;
        d[kModDestVco1]=d[kModDestVco2]=d[kModDestVco1_2Coarse]=d[kModDestVco1_2Fine]=8192;
        d[kModDestMixBalance]=(p.balance>>1)*256;
        d[kModDestMixSubOsc]=(p.sub>>1)*256;
        d[kModDestMixNoise]=(p.noise>>1)*256;
        d[kModDestAttack]=d[kModDestLfo1]=d[kModDestLfo2]=8192;
        d[kModDestTriggerEnv1]=d[kModDestTriggerEnv2]=0;
#ifdef SWARA_F08
        d[kModDestCv1]=m.fx.on?m.fx.x*128:0;
        d[kModDestCv2]=m.fx.on?m.fx.y*256:0;
#else
        d[kModDestCv1]=d[kModDestCv2]=0;
#endif
        output[kModDestVca]=255;
        ProcessModulationMatrix(m);
#ifdef SWARA_F08
        v.fx1=d[kModDestCv1]>>6;
        v.fx2=d[kModDestCv2]>>6;
#endif

        int cut=d[kModDestFilterCutoff];
        if(p.op!=kMixOpDuo)cut=S16ClipU14(cut+noteWord-8192);
        cut=S16ClipU14(cut+m.depth_env*s[kModSourceEnv1]);
        cut=S16ClipU14(cut+m.depth_lfo*avrlib::CenteredByte(s[kModSourceLfo2]));
        v.mod_cut=cut>>6;
        if((m.cut&1) && v.mod_cut)--v.mod_cut;
        v.mod_res=d[kModDestFilterResonance]>>6;
        for(int i=0;i<2;i++){
            output[kModDestLfo1+i]=d[kModDestLfo1+i]>>8;
            const int dest=kModDestTriggerEnv1+i;
            const bool high=d[dest]>6000;
            if(c.gate && high && !output[dest])env[i].Trigger(kEnvelopeAttack);
            output[dest]=high?255:0;
            if(mod_adsr)update_env(i,((d[kModDestAttack]>>7)-64)*2);
        }
        v.gate=c.gate;
        v.strike=c.strike;
        v.stage=env[1].stage();
        // FM-1 must stay silent on boot and after panic even if the user
        // removes both VCA routes. No free-running post-release retriggers.
        v.vca=(!c.gate && env[1].dead())?0:output[kModDestVca];
    }
    int pitch(int i) const {
        return (dst_[kModDestVco1+i]>>2)-2048+(dst_[kModDestVco1_2Coarse]>>4)-512
             +(dst_[kModDestVco1_2Fine]>>7)-64;
    }
};
}
