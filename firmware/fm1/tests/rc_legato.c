/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Compare the complete host stream against the frozen RC4 translation unit.
 * Capture pitch transitions as rendered. Do not prescribe a new glide law. */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
static void render(FILE *out){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);seq_output();cloud_service();fm1_ms+=6;
    assert(!filter_trip && !cloud_trip && fwrite(pcm,sizeof pcm,1,out)==1);
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *out=fopen(argv[1],"wb");assert(out);
    apply();instrument_boot();setup_boot();scan_library();
    play(43,117);render(out);play(61,90);render(out);
    assert(mono.patch.note==61 && mono.count==2);
    stop(61);render(out);assert(mono.patch.note==43 && mono.patch.velocity==117);
    stop(43);assert(!mono.patch.gate);
    for(int k=0;k<200;k++)render(out);
    pattern=(Pattern)INIT_PATTERN;pattern.length=4;pattern.division=7;pattern.gate=5;
    pattern.cell[0]=(Cell){48,SEQ_NOTE,112,12};
    pattern.cell[1]=(Cell){48,SEQ_TIE,80,7};
    pattern.cell[2]=(Cell){66,SEQ_TIE,80,1};
    pattern.cell[3]=(Cell){62,SEQ_REST,80,1};
    clock_start();render(out);assert(player.note==48 && generated.patch.gate);
    unsigned strike=player.strike,seen=0;
    for(int j=0;j<320;j++){
        render(out);
        if(playhead==1 || playhead==2){
            assert(player.strike==strike && player.note==(playhead==1?48:66));
            if(playhead==1)assert(generated.patch.gate);
            seen|=1u<<playhead;
        }else if(playhead==3){assert(!generated.patch.gate);seen|=8;}
        else if(playhead==0)strike=player.strike;
    }
    assert(seen==14 && !fclose(out));
    puts("PASS held-note fallback, same and changed pitch ties, no extra strike, rests and repeat");
}
