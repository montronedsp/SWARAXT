/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
typedef struct { uint8_t mix,decay,damp,on; } CloudPatch;
#define CLOUD_DEFAULT {54,104,75,0}

static inline int cloud_bound(int x,int b){return x>b?b:x< -b?-b:x;}
static inline int cloud_move(int x,int y,int step){
    return x+cloud_bound(y-x,step);
}
// Control conversion once per block. These are independent coordinates
// on the firmware curves. High DAMP corresponds to low Clouds feedback.
static inline int cloud_time(int d){return 11469+(20644*d+63)/127;}
static inline int cloud_lp(int d){return 31785-(12124*d+63)/127;}
static inline int cloud_mix(int m){return (17695*m+63)/127;}

// Full-scale synthetic noise and maximum decay can exceed the platform
// rails. Keep the unaltered sum through 22528, then approach 24576
// smoothly. Leave the existing 8192-count click allowance outside this
// bus. A bypass voice never reaches the knee (F08 limit 20480).
static inline int cloud_headroom(int n){
    if(n>=-22528 && n<=22528)return n;
    int a=n<0?-n:n;
    int y=24575-4194303/(a-20480);
    return n<0?-y:y;
}
