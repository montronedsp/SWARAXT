// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Materialize nonlinear laws and Eco coefficients from the pinned Classic model.
#define SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS 1
#include "Engine/Filter/SwaraXtFilter.h"
#include <cstdio>
#include <cstdlib>
using Board=swaraxt::Ir3109BoardCore;
constexpr double rate=2.*20000000/510;
constexpr int one=1<<23;
static void constant(const char *s,double v){
    std::printf("#define %s (%ld)\n",s,std::lround(v*one));
}
template<class F> void table(const char *name,int n,F f){
    std::printf("static const int32_t %s[%d]={\n",name,n);
    for(int k=0;k<n;k++)std::printf("%ld,%s",std::lround(f(k)*one),k%12==11?"\n":"");
    std::puts("};");
}
int main(){
    std::puts("// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n#include <stdint.h>");
    auto alpha=[](double t){return -std::expm1(-1/(rate*t));};
    auto tpt=[](double t){return 1/(1+2*rate*t);};
    constant("AC_IN",tpt(Board::kInputTau));
    constant("IN_RC",tpt(Board::kInputPoleTau));
    constant("AC_COMP",tpt(47220.*1e-7));
    constant("AC_SHARED",tpt(Board::kSharedOutputTau));
    constant("IV_RC",tpt(10000.*1e-11));
    constant("AC_OUT",tpt(33000.*4.7e-6));
    constant("OUT_RC",tpt(Board::kOutputPoleTau));
    constant("CV_C",alpha(Board::kCutoffCvTau));
    constant("CV_R",alpha(Board::kResonanceCvTau));
    constant("CV_A",alpha(Board::kVcaCvTau));
    constant("IN_VOLTS",Board::kSourceVoltsPerUnit);
    constant("COMP_RATIO",Board::kCompensationDivider/Board::kFeedbackDivider);
    constant("OUT_GAIN",68000./33000/Board::kSourceVoltsPerUnit);
    constant("INPUT_R",.68);
    constant("RELAX_R",.72);
    constexpr double thermal=2*swaraxt::kOtaThermalVoltageVolts;
    for(int i=0;i<2;++i){
        double scale=68000*(1./560+1./68000+1./(i?68000:100000))*thermal;
        table(i?"ota234":"ota1",24*256+1,[=](int j){return scale*std::tanh(j/(256.*scale));});
    }
    table("feedback_curve",16*512+1,[](int j){return std::tanh(j/512.*Board::kFeedbackDivider/thermal);});
    table("vca_curve",12*512+1,[](int j){return std::tanh(j/512.*Board::kVcaDivider/thermal);});
    table("cv_gain",255*16+1,[](int j){
        double hz=Board::cutoffHzFromCv(j*5./(255*16));
        double g=std::tan(swaraxt::kPi*std::clamp(hz,1.,.45*rate)/rate);
        return g/(1+g);
    });
    table("res_drive",256,[](int j){return (j/255.)*5*68000/33000;});
    table("vca_drive",256,[](int j){return (j/255.)*5*10000/33000;});
    std::puts("static const uint32_t panel_tenths[255]={");
    for(int j=0;j<=254;j++)
        std::printf("%ld,%s",std::lround(200000*std::exp2((j-254)/24.)),j%12==11?"\n":"");
    std::puts("};");
    swaraxt::FilterRateConverter fir;
    fir.prepare(2);
    constant("FIR_CENTER",2*fir.coefficientForTests(256));
    // Fold symmetric taps. Select one shift for each contiguous tap group.
    // Even the largest coefficient fits alongside a signed pair of Q15 samples.
    double bound=0;
    std::puts("static const int32_t odd_phase[128]={");
    for(int j=0;j<128;j++){
        double c=2*fir.coefficientForTests(2*j+1);
        int shift=15;
        while((1<<(shift-15+1))<=255-2*j)++shift;
        long q=std::lround(std::ldexp(c,shift));
        if(std::abs(q)>32767 || std::abs(c-2*fir.coefficientForTests(511-2*j))>1.e-14)std::abort();
        std::printf("%ld,%s",q,j%12==11?"\n":"");
        bound+=2*std::abs(std::ldexp(double(q),-shift));
    }
    if(bound>=4)std::abort();
    std::puts("};");
    std::fprintf(stderr,"Eco x2, half-sample FIR absolute sum %.9f, two 128-native-sample delays\n",bound);
}
