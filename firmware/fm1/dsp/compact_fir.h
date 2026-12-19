/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Factor the slowly varying outer coefficients as five cascaded
 * alternating eight-sample sums and an antisymmetric sparse FIR.
 * S[n] = x[n] - x[n-8] - S[n-1] evaluates exactly eight terms.
 * The state never rounds in the recurrence. Even at full scale, stage
 * five is bounded by 32768 * 8^5 = 2^30. One rounding after the cascade
 * returns to the history grid. All delays are relative to the original
 * fractional phase, including the previous odd output on decimation. */
static inline void tail_push(ClassicTail *s,unsigned j,int32_t x){
    unsigned pos=j&7;
    for(int i=0;i<5;++i){
        int32_t old=s->delay[i][pos];
        s->delay[i][pos]=x;
        x=x-old-s->sum[i];
        s->sum[i]=x;
    }
    s->history[j]=s->history[j+256]=(x+16384)>>15;
}
static __attribute__((noinline)) int32_t fractional(Classic *s,unsigned j,int32_t *down){
    const int32_t *x=s->input+j,*y=s->odd+j+1;
    const unsigned prev=(j+1)&255;
    tail_push(&s->upTail,j,x[0]);
    tail_push(&s->downTail,prev,y[0]);
    const int32_t *a=s->upTail.history+j,*b=s->downTail.history+prev;
    int32_t up=0,lo=0;
    // Q15 input to Q23. Q13 odd history to Q23 at half gain.
    #define PAIR(u,v,k,q) do { \
        up+=((k)*(u)+(1<<((q)-9)))>>((q)-8); \
        lo+=((k)*(v)+(1<<((q)-10)))>>((q)-9); \
    } while(0)
    #define INNER(i,j,k,q) PAIR(x[i]+x[j],y[i]+y[j],k,q);
    #define OUTER(i,j,k,q) PAIR(a[i]-a[j],b[i]-b[j],k,q);
    #include "classic_pairs.inc"
    #undef OUTER
    #undef INNER
    #undef PAIR
    *down=lo;
    return up;
}
