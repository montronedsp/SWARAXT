// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Compile the original trial from its pinned source alongside the candidate.
#include "classic.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <chrono>
#include <initializer_list>
namespace trial_a {
#include "classic_a.h"
}

static uint32_t seed=0x5a17u;
static uint32_t next_word(){
    seed=1664525u*seed+1013904223u;
    return seed;
}
static void same(const Classic &s,const trial_a::Classic &a){
#define MATCH(field) assert(!std::memcmp(&s.field,&a.field,sizeof a.field))
    MATCH(pole); MATCH(last); MATCH(inputLow); MATCH(iv); MATCH(outLow);
    MATCH(in); MATCH(comp); MATCH(shared); MATCH(out);
    MATCH(cutoff); MATCH(resonance); MATCH(amplitude);
    MATCH(input); MATCH(odd); MATCH(even); MATCH(align); MATCH(head); MATCH(primed);
#undef MATCH
}
template<bool old> static void benchmark(bool idle){
    Classic b{};
    trial_a::Classic a{};
    uint32_t hash=0;
    seed=0x5a17u;
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<200000;i++){
        int32_t x=idle?0:((int32_t)(next_word()>>24)-128)*65536;
        uint8_t level=idle?0:201;
        asm volatile("" : "+r"(x) : : "memory");
        int32_t y=old?trial_a::classic_process(&a,x,{222,36,level}):
                      classic_process(&b,x,{222,36,level});
        hash=hash*65599u+uint32_t(y);
    }
    auto elapsed=std::chrono::steady_clock::now()-start;
    std::printf("Host only %c %-6s %.1f ns/native frame, checksum %08x\n",old?'A':'B',
        idle?"idle":"driven",std::chrono::duration<double,std::nano>(elapsed).count()/200000,hash);
}
int main(){
    classic_prepare();
    unsigned count=0;
    for(int wait:{0,1,39,40,127,128,129,255,256,257,511,4097,65536}){
        Classic s{};
        trial_a::Classic a{};
        for(int i=0;i<wait+16384;i++){
            int t=i-wait;
            int32_t x=t<0 || (t>60 && t<12000)?0:t==0?-FQ:((int32_t)(next_word()>>18)-8192)*1024;
            uint8_t cutoff=t>=0 && t<12000?216:next_word()>>24;
            uint8_t res=t>=0 && t<12000?252:(next_word()>>24)&252;
            uint8_t vca=t>=60 && t<9000?0:next_word()>>24;
            int32_t y=classic_process(&s,x,{cutoff,res,vca});
            int32_t ref=trial_a::classic_process(&a,x,{cutoff,res,vca});
            assert(y==ref && s.excited==(t>=0));
            if(t<0)assert(y==0);
            if(t>=-2 || i%127==0)same(s,a);
            ++count;
        }
    }
    std::printf("PASS A/B %u exact frames, 13 wake offsets, CV changes, closed VCA, resonant tails and full state\n",count);
    for(int i=0;i<3;i++){
        benchmark<true>(true);benchmark<false>(true);
        benchmark<true>(false);benchmark<false>(false);
    }
}
