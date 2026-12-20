// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// Offline listening reference only, all samples and filter states in double.
#include <vector>
#include <algorithm>
#include <cmath>
static double clip(double x){return std::max(-32768.,std::min(x,32767.));}
extern "C" void reference(const double* src,double* out,int n,double delay,
                           double fb,double mix,int dub){
    const int k=int(delay);
    const double f=delay-k;
    constexpr int L=32;
    double h[2*L+1],sum=0;
    for(int j=-L;j<=L;++j){
        double t=3.14159265358979323846*(j-f);
        double a=3.14159265358979323846*j/L;
        sum+=(h[j+L]=(t==0?1:sin(t)/t)*(.42+.5*cos(a)+.08*cos(2*a)));
    }
    for(double &v:h)v/=sum;
    std::vector<double> memory(n+k+L+2);
    double loop=0,wet=0;
    for(int i=0;i<n;++i){
        double *p=memory.data()+i+L;
        double a=0;
        for(int j=-L;j<=L;++j)a+=p[-j]*h[j+L];
        // Convex feedback tap and intentional damping, with no quantization.
        loop+=((1-f)*p[0]+f*p[-1]-loop)*(dub?.375:.875);
        p[k]=clip(src[i]+fb*loop);
        wet=dub?.625*wet+.375*a:a;
        out[i]=clip(src[i]+mix*wet)-src[i];
    }
}
