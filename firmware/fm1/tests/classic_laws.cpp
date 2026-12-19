// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Check every representable Q23 argument inside each original transfer table.
#include "classic.h"
#include <cassert>
#include <cstdio>
namespace original {
#include "classic_a.h"
}
template<int bits,int end> static unsigned check(const int32_t *p,const int32_t *ref){
    constexpr int limit=end<<bits;
    for(int x=-limit-1;x<=limit+1;++x){
        int32_t a=original::curve(ref,x,bits,end);
        int32_t b=bipolar(p+end,rails(x,limit),bits);
        assert(a==b);
    }
    return 2u*limit+3;
}
int main(){
    classic_prepare();
    unsigned checked=check<15,6144>(hot.first,ota1);
    checked+=check<15,6144>(hot.later,ota234);
    checked+=check<14,8192>(hot.feedback,feedback_curve);
    checked+=check<14,6144>(hot.vca,vca_curve);
    for(int i=-8*FQ;i<=8*FQ;++i)assert(center_tap(i)==original::qm(i,FIR_CENTER));
    std::printf("PASS %u signed curve inputs including rails and overshoot, %d center gains\n",checked,16*FQ+1);
}
