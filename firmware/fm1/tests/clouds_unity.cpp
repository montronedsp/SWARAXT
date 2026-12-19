// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Exercise both compiled rate converters. Replace only the tank with
// unity, returning each channel from the Q21 mono sum of two equal inputs.
#include <cstdio>
#include <cstring>
#include <cassert>
#include "clouds.h"
static CloudStereo unity(int sum){return {sum>>1,sum>>1};}
#define cloud_tick(s,d,sum,time,lp) unity(sum)
#include "clouds_rate.h"
#undef cloud_tick
int main(){
    CloudBus b={};
    cloud_prepare();
    int16_t v;
    while(std::fread(&v,2,1,stdin)==1){
        CloudStereo w=cloud_rate(&b,nullptr,v,0,0);
        assert(w.l==w.r);
        assert(std::fwrite(&w.l,4,1,stdout)==1);
    }
}
