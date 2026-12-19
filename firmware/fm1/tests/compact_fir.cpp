// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent direct convolution. No recursive sums or duplicated rings.
#include "classic.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <algorithm>
#include <array>

using History=std::array<int32_t,256>;
static int32_t add(History& s,int32_t x){
    std::copy_backward(s.begin(),s.end()-1,s.end());
    s[0]=x;
    return x;
}
static int32_t smooth(const History &x){
    // Coefficients of (1 - z + ... - z^7)^5 by direct expansion.
    static const auto h=[](){
        std::array<int,36> c{};
        for(int i=0;i<32768;++i){
            int n=0;
            for(int j=0;j<15;j+=3)n+=(i>>j)&7;
            c[n]+=n&1?-1:1;
        }
        return c;
    }();
    int64_t v=0;
    for(int i=0;i<36;i++)v+=int64_t(x[i])*h[i];
    return int32_t((v+16384)>>15);
}
struct Direct {
    History raw{},tail{};
    int32_t one(int32_t sample,int bits){
        add(raw,sample);
        add(tail,smooth(raw));
        int64_t total=0;
        auto term=[&](int32_t v,int k,int q){
            const int shift=q-bits;
            total+=(int64_t(v)*k+(int64_t(1)<<(shift-1)))>>shift;
        };
        #define INNER(i,j,k,q) term(raw[i]+raw[j],k,q);
        #define OUTER(i,j,k,q) term(tail[i]-tail[j],k,q);
        #include "classic_pairs.inc"
        #undef OUTER
        #undef INNER
        assert(total>=INT32_MIN && total<=INT32_MAX);
        return int32_t(total);
    }
};
int main(){
    Classic s{};
    Direct in{},out{};
    uint32_t seed=75;
    auto random=[&](){seed=seed*1664525u+1013904223u;return int32_t(seed>>16)-32768;};
    for(unsigned i=0;i<131072;++i){
        unsigned j=(19-i)&255;
        int32_t x=random(),y=random();
        if(i<512){x=i?0:32768;y=-x;}
        else if(i<1536){x=32768;y=-32768;}
        else if(i<4096){x=(i&1)?32768:-32768;y=-x;}
        else if(i>=130560){x=y=0;}
        fir_push(s.input,j,x);
        fir_push(s.odd,(j+1)&255,y);
        int32_t dn;
        int32_t up=fractional(&s,j,&dn);
        assert(up==in.one(x,8) && dn==out.one(y,9));
        if(i>=130816)assert(!up && !dn);
    }
    puts("PASS 131072 frames in both FIR directions vs direct 64-bit convolution including full rails, alternating rails, impulse, random data and complete drain");
}
