/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Trial feedback prediction only. No integrator or coupling writes here.
 * Each preview knot spans 1/128 V. The signed Q14 intercept occupies
 * the top 18 bits and the nonnegative Q14 slope the bottom 14 bits.
 * Derive both from the same signed curves as the final Q23 evaluation. */
#pragma once
static struct {
    int32_t first[6145],later[6145],feedback[4097];
} preview
#if defined(SWARA_F03) && !defined(DINGHY_HOST)
    __attribute__((section(".pool.preview"),aligned(8)))
#endif
    ;
#ifdef SWARA_F12_DLY
// Reconstruct each signed Q23 knot BEFORE applying the existing Q14
// rounding. Negating the rounded positive half would change tie cases.
static int32_t preview_knot(const int32_t *p,int i){
    return i<0?-p[-i]:p[i];
}
#endif
static void preview_pack(int32_t *t,const int32_t *p,int n,int stride){
    for(int j=0;j<=n;++j){
        // Form differences after quantization so adjacent segments
        // meet monotonically. A unit slope rounds to the same 127
        // substeps when packed as 16383.
#ifdef SWARA_F12_DLY
        int idx=(j-n/2)*stride;
        int32_t value=(preview_knot(p,idx)+256)>>9;
        int32_t next=j==n?value:(preview_knot(p,idx+stride)+256)>>9;
#else
        int32_t value=(p[j*stride]+256)>>9;
        int32_t next=j==n?value:(p[(j+1)*stride]+256)>>9;
#endif
        int32_t slope=(next-value)*128;
        t[j]=value*16384+(slope<16384?slope:16383);
    }
}
static inline int32_t preview_curve(const int32_t *p,int32_t x){
    const int32_t k=p[x>>7];
    return ((k&~16383)+(k&16383)*(x&127)+8192)>>14;
}
static inline int preview_local(int32_t gain,int32_t drive){
    // Q15 gain <= 1/4 and Q13 feedback drive <= 4. With four
    // cascaded poles the small-signal return slope is below 0.009.
    return gain<=8192 && drive<=32768;
}
static inline int32_t preview_estimate(const Classic *s,int32_t dry,int32_t comp,int32_t g){
    const int32_t gain=(g+128)>>8,drive=(s->resonance+512)>>10;
    const int32_t a=(s->pole[0]+256)>>9,b=(s->pole[1]+256)>>9;
    const int32_t c=(s->pole[2]+256)>>9,d=(s->pole[3]+256)>>9;
    const int local=preview_local(gain,drive);
    // The integrator contains last output + previous increment.
    int32_t e=local?rails(2*s->pole[3]-s->last,5*FQ):s->last;
    for(int pass=0;pass<4;++pass){
        const int32_t del=(e-s->shared.state+256)>>9;
        // 21 is the nearest Q16 representation of AC_SHARED.
        const int32_t arg=((comp+256)>>9)-del+((del*21+32768)>>16);
        const int32_t fb=preview_curve(preview.feedback+2048,rails(arg,16*16384));
        int32_t u=((dry+256)>>9)+((drive*fb+4096)>>13);
        // Only the previews use Q14. The fourth increment adds to the
        // original Q23 state. No preview product requires a wide multiply.
        u=rails(a+((gain*preview_curve(preview.first+3072,rails(u-a,24*16384))+16384)>>15),5*16384);
        u=rails(b+((gain*preview_curve(preview.later+3072,u-b)+16384)>>15),5*16384);
        u=rails(c+((gain*preview_curve(preview.later+3072,u-c)+16384)>>15),5*16384);
        u=rails(s->pole[3]+((gain*preview_curve(preview.later+3072,u-d)+32)>>6),5*FQ);
        if(local){
            // Approximate four relaxed previews about e. For output u
            // and return slope -k, retain the first order correction
            // in k. 1611/2^18 approximates (1-.72)^4. 1/16 approximates
            // 4*.72*.28^3. The slope uses the feedback tanh derivative
            // and the upper bound g^4 for the OTA cascade.
            const int32_t g2=(gain*gain+8192)>>14; // Q16
            const int32_t g4=(g2*g2+8192)>>14;     // Q18
            const int32_t derivative=(16384-((fb*fb)>>14))*9340>>14;
            const int32_t k=(g4*((drive*derivative)>>13)+8192)>>14;
            const int32_t shift=u-s->last;
            const int32_t err=((shift+256)>>9)*1611;
            const int32_t adj=((u-e+256)>>9)-((shift+4096)>>13);
            return u-((err+adj*k+256)>>9);
        }
        // Stronger return paths retain all four nonlinear previews.
        e+=qm(RELAX_R,u-e);
    }
    return e;
}
