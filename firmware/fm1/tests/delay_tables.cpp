// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Independent full signed grids and original floor-index interpolation.
#include "classic.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <vector>
static uint64_t checked;
static void check(const int32_t* compact,const int32_t* rom,int radius,int bits,
                  const int32_t *packed,int stride){
    std::vector<int32_t> grid(2*radius+2);
    int32_t* zero=&grid[radius];
    for(int i=0;i<=radius;i++){zero[i]=rom[i];zero[-i]=-rom[i];}
    zero[radius+1]=rom[radius];
    int limit=radius<<bits;
    for(int x=-limit;x<=limit;x++){
        int i=x>>bits,f=x&((1<<bits)-1);
        int y=zero[i]+(((zero[i+1]-zero[i])*f+(1<<(bits-1))+(x>>31))>>bits);
        assert(y==bipolar(compact,x,bits));
    }
    checked+=2*limit+1;
    if(!packed)return;
    for(int j=0;j<=2*radius/stride;j++){
        int i=j*stride-radius;
        int a=(zero[i]+256)>>9,b=i==radius?a:(zero[i+stride]+256)>>9;
        int slope=(b-a)*128;
        assert(packed[j]==a*16384+(slope<16384?slope:16383));
    }
}
int main(){
    static_assert(sizeof hot==125416 && sizeof preview==65548,"resident tables");
    classic_prepare();
    check(hot.first,ota1,6144,15,preview.first,2);
    check(hot.later,ota234,6144,15,preview.later,2);
    check(hot.feedback,feedback_curve,8192,14,preview.feedback,4);
    check(hot.vca,vca_curve,6144,14,nullptr,0);
    printf("PASS %llu signed Q23 arguments and 16387 packed preview words, 106496 bytes recovered\n",
           (unsigned long long)checked);
}
