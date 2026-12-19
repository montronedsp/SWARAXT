// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "classic.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <climits>
#include <initializer_list>

// Cover every representable preview operand. Compare the packed read to
// independent rational interpolation of two rounded knots, then measure
// the discrepancy against the full nonlinear Q23 law on the same grid.
static void curve(const int32_t *packed,const int32_t *source,int radius,int bits,int stride,int gain){
    int worst=0,previous=INT_MIN;
    const int limit=radius*128;
    for(int x=-limit;x<=limit;++x){
        int i=(limit+x)/128,t=(limit+x)%128;
        int a=(source[i*stride]+256)>>9;
        int b=t?(source[(i+1)*stride]+256)>>9:a;
        int exact=(a*(128-t)+b*t+64)>>7;
        int y=preview_curve(packed+radius,x);
        assert(y==exact && previous<=y);
        previous=y;
        assert(int64_t(std::abs(y))*gain+16384<=INT_MAX);
        assert(int64_t(std::abs(y))*16384+128*16384+8192<=INT_MAX);
        int target=bipolar(source+radius*stride,x*512,bits);
        worst=std::max(worst,std::abs(target-512*y));
    }
    assert(worst<=544);
    std::printf("PASS %d monotone preview inputs, peak Q23 error %d, product bounded\n",limit*2+1,worst);
}
int main(){
    classic_prepare();
    const int ga=(cv_gain[4080]+128)>>8,rr=(res_drive[255]+512)>>10;
    assert(ga<=16834 && rr<=84404);
    assert(std::is_sorted(hot.gain,hot.gain+4082));
    assert(std::is_sorted(hot.res,hot.res+256));
    curve(preview.first,hot.first,3072,15,2,ga);
    curve(preview.later,hot.later,3072,15,2,ga);
    curve(preview.feedback,hot.feedback,2048,14,4,rr);
    assert(preview_local(8192,32768));
    assert(!preview_local(8193,32768) && !preview_local(8192,32769));
    // At the local boundary g^4 <= 1/256 and k <= 2335 in Q18.
    // The shift term is bounded by the two five-volt rails.
    static_assert(int64_t(10*16384)*1611+int64_t(10*(16384+1024))*2335+256<INT_MAX);
    Classic s{};
    for(int mask=0;mask<256;++mask){
        for(int q=0;q<4;++q)s.pole[q]=mask&(1<<q)?8*FQ:-8*FQ;
        s.last=mask&16?5*FQ:-5*FQ;
        s.shared.state=mask&32?6*FQ:-6*FQ;
        for(int g:{1,8192*256,8193*256,cv_gain[4080]})
            for(int r:{1,4*FQ,4*FQ+1024,res_drive[255]}){
                s.resonance=r;
                int32_t e=preview_estimate(&s,mask&64?12*FQ:-12*FQ,mask&128?4*FQ:-4*FQ,g);
                assert(std::abs(e)<6*FQ);
            }
    }
    puts("PASS 4096 feedback and pole rail combinations including both slope boundaries");
}
