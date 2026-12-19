// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Read the released Linux VST3 through its normal program and state interfaces.
// No editor, audio or MIDI device, preset save or installation.
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/base/ibstream.h"
#include <cassert>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
#define BORROWED \
  tresult queryInterface(const TUID,void** out) override { *out=nullptr;return kNoInterface; } \
  uint32 addRef() override {return 1;} uint32 release() override {return 1;}
struct Stream final:IBStream {
    BORROWED
    std::vector<char> bytes;
    int64 pos=0;
    tresult read(void*,int32,int32*) override {return kNotImplemented;}
    tresult write(void* p,int32 n,int32* done) override {
        assert(pos>=0 && n>=0 && pos+n<1048576);
        if(pos+n>(int64)bytes.size())bytes.resize(pos+n);
        if(n)std::memcpy(bytes.data()+pos,p,n);
        pos+=n;if(done)*done=n;return kResultOk;
    }
    tresult seek(int64 n,int32 mode,int64* result) override {
        pos=n+(mode==kIBSeekSet?0:mode==kIBSeekCur?pos:(int64)bytes.size());
        if(result)*result=pos;
        return kResultOk;
    }
    tresult tell(int64* result) override {*result=pos;return kResultOk;}
};
template<class T> T* query(FUnknown* p,const TUID id){
    T* t=nullptr;assert(p->queryInterface(id,(void**)&t)==kResultOk && t);return t;
}
int main(int argc,char** argv){
    assert(argc==3);
    auto h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!h){std::cerr<<dlerror()<<'\n';return 1;}
    assert(((bool(*)(void*))dlsym(h,"ModuleEntry"))(h));
    auto* f=((IPluginFactory*(*)())dlsym(h,"GetPluginFactory"))();assert(f);
    PClassInfo info{};
    for(int i=0;i<f->countClasses();i++){
        assert(f->getClassInfo(i,&info)==kResultOk);
        if(!strcmp(info.category,kVstAudioEffectClass))break;
    }
    assert(std::string(info.name)=="Swara XT");
    IComponent* c=nullptr;
    assert(f->createInstance(info.cid,INLINE_UID_OF(IComponent),(void**)&c)==kResultOk && c);
    assert(c->initialize(nullptr)==kResultOk);
    TUID ctrl{};assert(c->getControllerClassId(ctrl)==kResultOk);
    IEditController* e=nullptr;
    assert(f->createInstance(ctrl,INLINE_UID_OF(IEditController),(void**)&e)==kResultOk && e);
    assert(e->initialize(nullptr)==kResultOk);
    auto* cp=query<IConnectionPoint>(c,INLINE_UID_OF(IConnectionPoint));
    auto* ep=query<IConnectionPoint>(e,INLINE_UID_OF(IConnectionPoint));
    assert(cp->connect(ep)==kResultOk);assert(ep->connect(cp)==kResultOk);
    auto* a=query<IAudioProcessor>(c,INLINE_UID_OF(IAudioProcessor));
    ProcessSetup setup{kRealtime,kSample32,128,44100};
    assert(a->setupProcessing(setup)==kResultOk);
    assert(c->setActive(true)==kResultOk);
    ParamID program=0;
    int count=0;
    for(int i=0;i<e->getParameterCount();i++){
        ParameterInfo p{};assert(e->getParameterInfo(i,p)==kResultOk);
        if(p.flags&ParameterInfo::kIsProgramChange){
            assert(!count);program=p.id;count=p.stepCount+1;
        }
    }
    std::cerr<<"Factory programs "<<count<<'\n';assert(count==57);
    for(int i=0;i<count;i++){
        double value=(double)i/(count-1);
        String128 text{};
        assert(e->getParamStringByValue(program,value,text)==kResultOk);
        std::string name;
        for(auto ch:text){if(!ch)break;assert(ch<128);name+=char(ch);}
        e->setParamNormalized(program,value);
        Stream s;assert(c->getState(&s)==kResultOk);
        std::string raw(s.bytes.begin(),s.bytes.end());
        auto x=raw.find("<?xml");assert(x!=std::string::npos);
        auto end=raw.find('\0',x);assert(end!=std::string::npos);
        assert(raw.find("currentProgram=\""+std::to_string(i)+"\"")!=std::string::npos);
        std::ofstream out(std::string(argv[2])+"/"+std::to_string(i)+".xml");
        out<<raw.substr(x,end-x);assert(out);
        std::cout<<i<<'\t'<<name<<'\n';
    }
    c->setActive(false);cp->disconnect(ep);ep->disconnect(cp);
    cp->release();ep->release();a->release();
    e->terminate();e->release();c->terminate();c->release();f->release();
    assert(((bool(*)())dlsym(h,"ModuleExit"))());
    dlclose(h);
}
