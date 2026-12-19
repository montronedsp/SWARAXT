// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// SWARA XT original HdVoice pitch, routing and mixer. One audio-owned engine.
#include "dual.h"
#include "pair.hpp"
#include "integer_mix.hpp"
#ifdef SWARA_F04
#include "motion.hpp"
#endif

namespace fm02 {
struct Engine {
    Pair pair{};
#ifdef SWARA_F04
    Motion motion{};
#endif
    HdSubOscillator sub{};
    HdTransientGenerator transient{};
    uint8_t triggers=0;
    bool ready=false;

    void init() {
        pair.init();
#ifdef SWARA_F04
        motion.init(pair.random);
#endif
        transient.Init(&pair.random);
        ready=true;
    }
    uint8_t mask(const DualPatch& p) const {
        static constexpr uint8_t four[]={4,1,8,2},eight[]={4,1,8,8,2,4,8,2};
        switch(p.op){
            case kMixOpPingPong2:return triggers&1?14:13;
            case kMixOpPingPong4:return four[triggers&3];
            case kMixOpPingPong8:return eight[triggers&7];
            case kMixOpPingPongSeq:return p.mask; // high nibble of the live SEQ source
            default:return 255;
        }
    }
    void mix(const DualPatch &p,uint8_t *out) {
        // PatchBridge halves each public value first. The three 14-bit
        // destinations then shift by 6, 7 and 8 bits, respectively.
        const unsigned enabled=mask(p);
#ifdef SWARA_F04
        unsigned b=motion.dst_[kModDestMixBalance]>>6, a=255-b;
        unsigned level=motion.dst_[kModDestMixSubOsc]>>7, noise=motion.dst_[kModDestMixNoise]>>8;
#else
        unsigned b=(p.balance>>1)*4u, a=255-b;
        unsigned level=(p.sub>>1)*2u, noise=p.noise>>1;
#endif
        if(enabled!=255) {
            if((enabled&3)!=3) {
                a=enabled&2?255:0;
                b=enabled&1?255:0;
            }
            if(!(enabled&4))level=0;
            if(!(enabled&3))level*=2;
            if(!(enabled&8))noise=0;
            if(enabled==8)noise*=2;
        }
        const unsigned bits=256u-(1u<<(b>>5));
        for(int i=0;i<40;i++){
            const uint8_t x=pair.raw[0][i], y=pair.raw[1][i];
            // Truncate each operand before summing, as HdVoice::HalfMix does.
            const uint8_t half=(x>>1)+(y>>1);
            if(!(a|b)){out[i]=128;continue;}
            switch(p.op) {
                case kMixOpRingMod:{
                    const int product=avrlib::CenteredByte(x)*avrlib::CenteredByte(y);
                    out[i]=sw_mix(x,avrlib::SignedHighByte(product)+128,b);
                    break;
                }
                case kMixOpXor:out[i]=x^y^b;break;
                case kMixOpFuzz:out[i]=sw_mix(half,wav_res_distortion[half],b);break;
                case kMixOpFold:out[i]=sw_mix(half,static_cast<uint8_t>(half+128),b);break;
                case kMixOpBits:out[i]=half&bits;break;
                default:out[i]=(x*a+y*b)>>8;break;
            }
        }
        if(p.subshape<kSubOscClick)sub.RenderNaiveByte(p.subshape,out,level);
        else transient.RenderNaiveByte(p.subshape,out,level<128?2*level:level);
#ifdef SWARA_F04
        motion.audio=out[0]; // HdVoice::buffer_[0] before noise
#endif
        // Hold the sub-inclusive byte. Noise still advances every sample.
        const unsigned hold=p.op==kMixOpCrush4?4:p.op==kMixOpCrush8?8:1;
        uint8_t r=pair.random.GetByte();
        for(unsigned i=0;i<40;i+=hold){
            const auto v=out[i];
            for(unsigned k=0;k<hold;k++){
                r=static_cast<uint8_t>(r*73+1);
                out[i+k]=sw_mix(v,r,noise);
            }
        }
    }

    void render(const SwControls& c,const DualPatch& p,int bend,bool trigger,bool audible,uint8_t *out) {
        if(!ready)init();
        if(trigger){
            ++triggers;transient.Trigger();
#ifndef SWARA_F04
            pair.strike();
#endif
        }
        const bool duo=p.op==kMixOpDuo;
        for(int i=0;i<2;++i){
            const int shape=p.shape[i],range=i?p.range2:c.range;
            const int base=(!i && duo && p.bass)?p.bass:c.note;
            int pitch=(base+(shape==kRealFm?0:range))*128+bend+(i?p.detune:0);
#ifdef SWARA_F04
#ifdef SWARA_F07
            if(p.motion.pitchWord && !(!i && duo && p.bass))pitch+=(int)p.motion.pitchWord-c.note*128;
#endif
            pitch+=motion.pitch(i);
            const uint8_t timbre=motion.dst_[kModDestPwm1+i]>>7;
#else
            const uint8_t timbre=i?p.second:c.timbre;
#endif
            if(pitch>=16384)pitch=14848+(pitch-14848)%1536;
            // The F01-D saw on the original lane has a MIDI-zero lower stop.
            // That stop cannot depend on the mixer or the other oscillator.
            if(pitch<0 && !i && shape==kRealSaw && range>=-24) pitch=0;
            const uint32_t step=sw_pitch24(pitch);
            if(!i)sub.set_increment(step>>1);
            pair.render(i,i && duo && !p.bass?0:shape,pitch<1536?12:pitch>>7,
                        timbre,range,step,p.op==kMixOpSync);
        }
#ifdef SWARA_F04
        motion.audio=pair.raw[0][0]; // retained even on a silent block
#endif
        if(audible)mix(p,out);
        else for(int i=0;i<40;i++)out[i]=128;
    }
};
static Engine engine;
} // namespace fm02
#ifdef SWARA_F05
extern "C" uint8_t dual_random_byte(){return fm02::engine.pair.random.state_msb();}
#endif
extern "C" void dual_reset() { fm02::engine=fm02::Engine{}; }
#ifdef SWARA_F04
extern "C" void dual_render(SwVoice *v,const SwControls *c,const DualPatch *p,int bend,int strike,uint8_t *out) {
    auto& e=fm02::engine;
    if(!e.ready)e.init();
    if(strike){
        // NoteOn samples Random before the two oscillator resets consume
        // their bytes. S&H and Noise then see the post-reset stream.
        e.motion.modulation_sources_[fm02::kModSourceRandom]=e.pair.random.state_msb();
        e.pair.strike();
    }
    e.motion.control(*v,*c,*p,strike,e.pair.random);
    e.render(*c,*p,bend,strike,v->vca!=0,out);
}
#else
extern "C" void dual_render(const SwControls *c,const DualPatch *p,int bend,int strike,int audible,uint8_t *out) {
    fm02::engine.render(*c,*p,bend,strike,audible,out);
}
#endif
#ifdef FM02_TRACE
extern "C" uint32_t dual_phase(int i){return fm02::engine.pair.osc[i].phase();}
extern "C" const uint8_t *dual_wrap(){return fm02::engine.pair.sync;}
extern "C" const uint8_t *dual_lane(int i){return fm02::engine.pair.raw[i];}
#endif
