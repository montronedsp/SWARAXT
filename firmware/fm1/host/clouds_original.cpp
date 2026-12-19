// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Link separately from the port. No changes to the pinned headers.
// Static storage mirrors Clouds' zero-initialized processor before Init.
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include "clouds/dsp/frame.h"
#include "clouds/dsp/fx/reverb.h"
static clouds::Reverb original;
static uint16_t store[16384];
int main(int argc,char **argv){
    assert(argc==2);
    original.Init(store);
    const bool wet=std::atoi(argv[1])!=0;
    float p[3];
    clouds::FloatFrame block[32];
    while(std::fread(p,sizeof p,1,stdin)==1){
        assert(std::fread(block,sizeof block,1,stdin)==1);
        // p: effective reverb_amount (after freeze), feedback, mix dial.
        original.set_diffusion(.7f);
        original.set_input_gain(.2f);
        original.set_time(.35f+.63f*p[0]);
        original.set_lp(.6f+.37f*p[1]);
        original.set_amount(wet?1.f:.54f*p[2]);
        original.Process(block,32);
        assert(std::fwrite(block,sizeof block,1,stdout)==1);
    }
    assert(std::feof(stdin));
}
