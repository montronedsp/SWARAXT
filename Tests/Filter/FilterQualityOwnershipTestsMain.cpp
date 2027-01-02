// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <JuceHeader.h>
#include "Plugin/PluginProcessor.h"
#include "Plugin/SwaraXtParameterLayout.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <vector>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace swaraxt {
struct FilterQualityTestAccess {
    struct State { int phase, remaining; FilterQuality applied, pending, actual; float gain; };
    static State state(const SwaraXtEngine& engine)
    {
        return { static_cast<int>(engine.qualityFadePhase_), engine.qualitySamplesRemaining_,
            engine.appliedFilterQuality_, engine.pendingFilterQuality_, engine.filter_.quality(), engine.qualityGain_ };
    }
    static void boundary(SwaraXtEngine& engine) { engine.applyPendingFilterQuality(); }
    static float gain(SwaraXtEngine& e){return e.nextQualityGain();}
    static int ramp(const SwaraXtEngine& e){return e.qualityRampSamples_;}
    static void sleep(SwaraXtEngine& e){e.enterDormant();}
};
}
namespace {
using namespace swaraxt;
using Access=FilterQualityTestAccess;
using Q=FilterQuality;
using Clock=std::chrono::steady_clock;
int failures=0;
thread_local bool audioScope=false;
thread_local uint64_t audioAllocations=0;
#if defined(_MSC_VER) && defined(_DEBUG)
int __cdecl heapAudit(int kind,void*,size_t,int,long,const unsigned char*,int){if(audioScope && kind==_HOOK_ALLOC)++audioAllocations;return 1;}
#endif
void check(bool ok,const char* message){if(!ok){++failures;std::printf("FAIL: %s\n",message);}}
bool sameBits(float a,float b){return std::memcmp(&a,&b,sizeof(a))==0;}
bool unity(float gain){return sameBits(gain,1.f);}
void set(SwaraXtAudioProcessor& p,const char* id,float value){auto* v=p.getApvts().getParameter(id);check(v!=nullptr,id);if(v)v->setValueNotifyingHost(v->convertTo0to1(value));}
void neutral(SwaraXtAudioProcessor& p,int fx){
    set(p,IDs::osc1Shape,1);set(p,IDs::osc1Param,0);set(p,IDs::osc1Range,0);set(p,IDs::osc2Shape,0);
    set(p,IDs::mixBalance,0);set(p,IDs::mixSub,0);set(p,IDs::mixNoise,0);set(p,IDs::filterCutoff,10000);
    set(p,IDs::filterResonance,1);set(p,IDs::filterKeyTracking,.5f);set(p,IDs::filterEnvDepth,0);set(p,IDs::filterLfoDepth,0);
    set(p,IDs::perfGlide,0);set(p,IDs::postMixer,0);set(p,IDs::master,.5f);set(p,IDs::seqMode,0);
    set(p,IDs::fxRenderer,0);
    set(p,IDs::dspFxProgram,static_cast<float>(fx));set(p,IDs::dspFxParam1,64);set(p,IDs::dspFxParam2,32);
    for(const auto* id:{IDs::env1Attack,IDs::env1Decay,IDs::env1Release,IDs::env2Attack,IDs::env2Decay,IDs::env2Release})set(p,id,0);
    set(p,IDs::env1Sustain,127);set(p,IDs::env2Sustain,127);
    for(int row=1;row<=12;++row){const auto id="mod.row"+std::to_string(row)+".amount";set(p,id.c_str(),row==9?63.f:0.f);}
}
void process(SwaraXtAudioProcessor& p,juce::AudioBuffer<float>& audio,juce::MidiBuffer& midi){
    audioScope=true;p.processBlock(audio,midi);audioScope=false;midi.clear();
}

// Gain-only reference preserves the original controller's retarget/restart
// arithmetic. Audio comparisons additionally run the original engine source.
struct LegacyQuality {
    Q requested=Q::normal,pending=Q::normal,applied=Q::normal;
    int phase=0,remaining=0,ramp=78;float gain=1,increment=0;
    void fadeOut(){phase=1;remaining=ramp;increment=(0.f-gain)/static_cast<float>(remaining);}
    void boundary(){pending=requested;if(pending==applied && phase==0)return;if(pending!=applied && phase!=1)fadeOut();}
    float next(){
        if(remaining<=0)return gain;gain+=increment;if(--remaining>0)return gain;
        if(phase==1){gain=0;applied=pending;phase=2;remaining=ramp;increment=(1.f-gain)/static_cast<float>(remaining);}
        else if(phase==2){gain=1;phase=0;increment=0;if(pending!=applied)fadeOut();}
        return gain;
    }
};
void classicTiming(){
    for(auto initial:{Q::eco,Q::normal,Q::high})for(int pattern=0;pattern<4;++pattern){
        auto e=std::make_unique<SwaraXtEngine>();e->setFilterQuality(initial);e->prepare(48000,64);
        LegacyQuality old;old.requested=old.pending=old.applied=initial;old.ramp=Access::ramp(*e);
        check(old.ramp==78,"quality ramp remains 78 native samples");
        for(int n=0;n<1600;++n){
            if(n%40==0){
                if(n>=80 && n<720 && (pattern==3 || n%((pattern+1)*80)==0))old.requested=static_cast<Q>((n/40+pattern)%3);
                e->setFilterQuality(old.requested);old.boundary();Access::boundary(*e);
            }
            const auto a=Access::gain(*e),b=old.next();const auto s=Access::state(*e);
            check(sameBits(a,b)&&s.phase==old.phase&&s.remaining==old.remaining&&s.pending==old.pending&&s.applied==old.applied&&s.actual==old.applied,
                  "Classic-only sample timing and quality match the legacy controller");
        }
    }
}

struct Render { std::vector<float> audio;std::vector<double> times;std::vector<uint32_t> trace;uint64_t allocations=0; };
Render render(double rate,int block,int fx,Q initial,int pattern,bool release,int count=8192){
    auto p=std::make_unique<SwaraXtAudioProcessor>();neutral(*p,fx);p->setFilterQuality(initial);
    p->prepareToPlay(rate,block);
    Render out;out.audio.reserve(static_cast<size_t>(count));out.times.reserve(static_cast<size_t>(count/block+1));out.trace.reserve(static_cast<size_t>(count/block+1)*8);
    bool changedOut=false,changedIn=false;
    juce::AudioBuffer<float> audio(2,block);juce::MidiBuffer midi;midi.ensureSize(4096);
    for(int pos=0;pos<count;pos+=block){
        if(pos==0)midi.addEvent(juce::MidiMessage::noteOn(1,48,static_cast<juce::uint8>(110)),0);
        if(release && pos==4096)midi.addEvent(juce::MidiMessage::noteOff(1,48),0);
        if(pattern==1 && pos>=1024 && pos<=6144 && pos%512==0)
            p->setFilterQuality(static_cast<Q>((static_cast<int>(initial)+5-((pos-1024)/512)%3)%3));
        if(pattern==2 && pos>=1024 && pos<3072 && pos%64==0)p->setFilterQuality(static_cast<Q>((pos/64)%3));
        if (pattern == 4 && (pos == 1024 || pos == 3072))
            p->selectFilterUltra(pos == 1024);
        if(pattern==3){
            if(pos==1024)p->setFilterQuality(static_cast<Q>((static_cast<int>(initial)+1)%3));
            const auto s=Access::state(p->engineForTests());
            if(s.phase==1 && !changedOut){p->setFilterQuality(Q::high);changedOut=true;}
            if(s.phase==2 && !changedIn){p->setFilterQuality(Q::eco);changedIn=true;}
        }
        audioScope=true;const auto start=Clock::now();p->processBlock(audio,midi);const auto end=Clock::now();audioScope=false;midi.clear();
        out.times.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        const int take=std::min(block,count-pos);out.audio.insert(out.audio.end(),audio.getReadPointer(0),audio.getReadPointer(0)+take);
        const auto s=Access::state(p->engineForTests());uint32_t gain=0;std::memcpy(&gain,&s.gain,sizeof(gain));
        for(auto v:{static_cast<uint32_t>(s.phase),static_cast<uint32_t>(s.remaining),static_cast<uint32_t>(s.applied),static_cast<uint32_t>(s.pending),static_cast<uint32_t>(s.actual),gain,0u,p->engineForTests().debugInternalBlockCount()})out.trace.push_back(v);
        check(std::all_of(audio.getReadPointer(0),audio.getReadPointer(0)+take,[](float x){return std::isfinite(x);}),"processor output finite");
        if (pattern == 4 && (pos == 1536 || pos == 3584))
            check(p->engineForTests().filter().ultra() == (pos == 1536) && s.actual == initial && unity(s.gain),
                  "active playback adopts Ultra independently of quality");
    }
    out.allocations=audioAllocations;audioAllocations=0;check(out.allocations==0,"quality operations allocate no callback memory");
#if defined(SWARAXT_RESEARCH_CLASSIC_HALFBAND)
    constexpr int expectedClassicLatency = 6;
#else
    constexpr int expectedClassicLatency = 256;
#endif
#if defined(SWARAXT_RESEARCH_HOST_HYBRID)
    const int expectedHostLatency = rate >= SwaraXtEngine::kInternalSampleRate ? 8 : 128;
#else
    constexpr int expectedHostLatency = 128;
#endif
    const auto expected = static_cast<int>(std::ceil((expectedClassicLatency + expectedHostLatency)
                                                    * rate / SwaraXtEngine::kInternalSampleRate));
    check(p->getLatencySamples() == expected, "quality and filter changes preserve the configured host latency");
    return out;
}
void ultraTransitions()
{
    for (auto quality : {Q::eco, Q::normal, Q::high})
    {
        SwaraXtAudioProcessor p;
        p.setFilterQuality(quality);
        p.prepareToPlay(48000, 128);
        auto& e = p.engineForTests();
        const int factor = e.filter().oversamplingFactor();
        const int budget = e.filter().solverIterationLimit();
        check(!p.filterUltra() && !e.filter().ultra(), "Ultra starts off");
        const int ramp = Access::ramp(e);
        for (bool enabled : {true, false})
        {
            p.selectFilterUltra(enabled);
            Access::boundary(e);
            for (int i = 0; i < ramp - 1; ++i)
            {
                Access::gain(e);
                check(e.filter().ultra() != enabled, "old feedback remains during fade out");
            }
            check(Access::gain(e) == 0.f && e.filter().ultra() == enabled,
                  "Ultra changes only at zero gain");
            for (int i = 0; i < ramp; ++i) Access::gain(e);
            check(unity(Access::state(e).gain) && e.filter().quality() == quality
                  && e.filter().oversamplingFactor() == factor && e.filter().solverIterationLimit() == budget,
                  "Ultra never changes the selected quality or budget");
        }

        p.selectFilterUltra(true);
        Access::boundary(e);
        Access::gain(e);
        p.selectFilterUltra(false);
        Access::boundary(e);
        for (int i = 0; i < 2 * ramp; ++i) Access::gain(e);
        check(!e.filter().ultra() && unity(Access::state(e).gain), "latest request wins during fade out");
        p.selectFilterUltra(true);
        Access::boundary(e);
        for (int i = 0; i < ramp; ++i) Access::gain(e);
        p.selectFilterUltra(false);
        Access::boundary(e);
        for (int i = 0; i < 2 * ramp; ++i) Access::gain(e);
        check(!e.filter().ultra() && unity(Access::state(e).gain), "reversal during fade in settles");

        juce::MemoryBlock standard, ultra;
        p.getStateInformation(standard);
        p.selectFilterUltra(true);
        p.getStateInformation(ultra);
        p.setCurrentProgram(1);
        check(p.filterUltra(), "factory browsing retains Ultra");
        p.setStateInformation(standard.getData(), static_cast<int>(standard.getSize()));
        check(!p.filterUltra(), "absent Ultra record restores standard feedback");
        p.setStateInformation(ultra.getData(), static_cast<int>(ultra.getSize()));
        p.prepareToPlay(48000, 128);
        check(p.filterUltra() && e.filter().ultra() && e.filter().quality() == quality,
              "restoration and prepare preserve both controls");
        p.setFilterQuality(quality == Q::high ? Q::eco : Q::high);
        e.reset();
        check(e.filter().ultra(), "changing quality retains Ultra");

        for (int fx : {0, 8})
        {
            const auto standardRender = render(48000, 128, fx, quality, 0, true);
            const auto switched = render(48000, 128, fx, quality, 4, true);
            check(std::equal(standardRender.audio.begin(), standardRender.audio.begin() + 1024,
                             switched.audio.begin()), "playback is identical before the Ultra switch");
            check(!std::equal(standardRender.audio.begin() + 1536, standardRender.audio.begin() + 3072,
                              switched.audio.begin() + 1536), "Ultra changes the driven filter output");
        }
    }
}

void resetAndIdle(){
    for(int operation=0;operation<3;++operation){
        auto e=std::make_unique<SwaraXtEngine>();e->prepare(48000,64);e->reset();e->setFilterQuality(Q::eco);Access::boundary(*e);Access::gain(*e);
        Access::boundary(*e);e->setFilterQuality(Q::high);
        if(operation==0)e->reset();else if(operation==1)e->prepare(96000,128);else Access::sleep(*e);
        const auto s=Access::state(*e);check(s.phase==0&&unity(s.gain)&&s.actual==Q::high,"hard lifecycle boundary snaps latest requests and releases admission");
    }
    auto p=std::make_unique<SwaraXtAudioProcessor>();neutral(*p,0);p->prepareToPlay(48000,32);
    juce::AudioBuffer<float> audio(2,32);juce::MidiBuffer midi;
    p->setFilterQuality(Q::high);
    for(int n=0;n<200;++n)process(*p,audio,midi);
    check(p->filterQuality() == Q::high, "idle processor retains the requested Classic quality");
    midi.addEvent(juce::MidiMessage::noteOn(1,60,static_cast<juce::uint8>(100)),17);for(int n=0;n<40;++n)process(*p,audio,midi);
    auto s=Access::state(p->engineForTests());
    check(!p->engineForTests().dormantForTests() && unity(s.gain) && s.actual == Q::high,
          "wake adopts the requested quality at unity");
    p->setFilterQuality(Q::eco);for(int n=0;n<4;++n)process(*p,audio,midi);
    juce::MemoryBlock state;p->getStateInformation(state);p->setStateInformation(state.getData(),static_cast<int>(state.getSize()));process(*p,audio,midi);
    s=Access::state(p->engineForTests());check(s.phase==0&&unity(s.gain)&&s.actual==Q::eco,"host restore cancels old quality ownership on audio reset");
    process(*p,audio,midi);p->setFilterQuality(Q::high);
    for(int n=0;n<4;++n)process(*p,audio,midi);
    p->setFilterQuality(Q::normal);p->prepareToPlay(96000,128);
    s=Access::state(p->engineForTests());check(s.phase==0&&unity(s.gain)&&s.actual==Q::normal,"processor reprepare and resampler reset snap pending ownership");
    p->releaseResources();p->setFilterQuality(Q::high);p->prepareToPlay(48000,32);
    s=Access::state(p->engineForTests());check(s.phase==0&&unity(s.gain)&&s.actual==Q::high,"resource release and prepare retain the latest requests");
}
template<class T>void binary(const std::filesystem::path& path,const std::vector<T>& data){std::ofstream stream(path,std::ios::binary);stream.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()*sizeof(T)));stream.flush();check(stream.good(),"measurement file written");}
void exportClassic(const std::filesystem::path& out){
    int cases=0;
    for(double rate:{44100.,48000.,96000.,192000.})for(int block:{1,32,128})for(auto q:{Q::normal,Q::high,Q::eco})for(int pattern=0;pattern<4;++pattern)for(int fx:{0,8}){
        auto a=render(rate,block,fx,q,pattern,true,8192);
        const auto name=std::to_string(static_cast<int>(rate))+"-"+std::to_string(block)+"-"+std::to_string(static_cast<int>(q))+"-"+std::to_string(pattern)+"-"+std::to_string(fx);
        binary(out/(name+".f32"),a.audio);binary(out/(name+".state"),a.trace);++cases;
    }
    std::printf("Classic audio/state exports: %d cases.\n",cases);
}
void benchmark(const std::filesystem::path& out){
    std::ofstream csv(out/"cpu.csv");csv<<"trial,rate,block,dual,quality,changes,window,count,max_us,p99_us,mean_us,deadline_us\n";
    for(int trial=0;trial<3;++trial)for(double rate:{44100.,48000.,96000.,192000.})for(int block:{64,128,256})for(auto q:{Q::normal,Q::high})for(int changes:{0,1}){
        const auto a=render(rate,block,8,q,changes,false,static_cast<int>(rate/2));
        for(int window=0;window<3;++window){
            if(window==2 && !changes)continue;
            std::vector<double> times;
            for(size_t i=0;i<a.times.size();++i){
                const bool native=a.trace[i*8+7]!=(i?a.trace[(i-1)*8+7]:0);
                const bool cycle=a.trace[i*8]!=0 || (i && (a.trace[(i-1)*8]!=0 || a.trace[(i-1)*8+2]!=a.trace[i*8+2]));
                if(window==0 || (window==1 && native) || (window==2 && cycle))times.push_back(a.times[i]);
            }
            if(times.empty())continue;std::sort(times.begin(),times.end());
            csv<<trial<<','<<rate<<','<<block<<','<<0<<','<<static_cast<int>(q)<<','<<changes<<','<<window<<','<<times.size()<<','<<times.back()<<','<<times[times.size()*99/100]<<','<<std::accumulate(times.begin(),times.end(),0.)/static_cast<double>(times.size())<<','<<block/rate*1e6<<'\n';
        }
    }
    csv.flush();check(csv.good(),"benchmark CSV written");
}
void stress(const std::filesystem::path& out){
    std::ofstream csv(out/"stress.csv");csv<<"rate,block,dual,max_us,p99_us,deadline_us\n";
    for(double rate:{44100.,48000.,96000.,192000.,384000.})for(int block:{1,16,32,64,128,256}){
        auto a=render(rate,block,8,Q::normal,2,true,8192);check(!a.audio.empty(),"bounded stress render completes");
        std::sort(a.times.begin(),a.times.end());csv<<rate<<','<<block<<','<<0<<','<<a.times.back()<<','<<a.times[a.times.size()*99/100]<<','<<block/rate*1e6<<'\n';
    }
    csv.flush();check(csv.good(),"stress callback measurements written");
}
}
int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI init;std::setvbuf(stdout,nullptr,_IONBF,0);
#if defined(_MSC_VER) && defined(_DEBUG)
    const auto oldHook=_CrtSetAllocHook(heapAudit);
#endif
    const std::string mode=argc>1?argv[1]:"contracts";
    if(mode=="contracts"){classicTiming();resetAndIdle();ultraTransitions();}
    else if((mode=="export"||mode=="bench"||mode=="stress")&&argc==3){std::filesystem::path out=argv[2];std::filesystem::create_directories(out);if(mode=="export")exportClassic(out);else if(mode=="stress")stress(out);else benchmark(out);}
    else return 2;
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetAllocHook(oldHook);
#endif
    std::printf("Quality ownership: %d failures.\n",failures);return failures?1:0;
}
