// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Host reference only. Reconstruct the original-rate fixed tank and the
// R1 one-block return with either the frozen or corrected conversion.
#include <cstdio>
#include <cstring>
#include <cassert>
#include "clouds_rate.h"
static int16_t delay[CLOUD_SIZE];
int main(){
    cloud_prepare();
    CloudBus b={};
    cloud_init(&b.core);
    b.time=cloud_time(108);b.lp=cloud_lp(67);
    CloudStereo pending[256]={};
    int mix=0;
    int16_t x;
    unsigned i=0;
    while(std::fread(&x,2,1,stdin)==1){
        CloudStereo w=pending[i%256];
        pending[i%256]=cloud_rate(&b,delay,x,cloud_time(108),cloud_lp(67));
        if(i>=256)mix=cloud_move(mix,cloud_mix(84),80);
        int16_t out[2]={int16_t(cloud_headroom(x+cloud_mul(w.l-x,mix))),
                        int16_t(cloud_headroom(x+cloud_mul(w.r-x,mix)))};
        assert(std::fwrite(out,4,1,stdout)==1);
        ++i;
    }
}
