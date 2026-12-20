/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Compile the same drive against the sealed R4 app and the F10 app.
 * Emit the full stereo output, including bypass transitions, then tank RAM. */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include "board_modes.h"
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>

#ifdef CHECK_R4
static void math_checks(void){
    SwVoice v=SW_INIT;
    for(unsigned i=0;i<22491;i++){
        v.clock=i;
        v.prev=-16384;v.now=16384;
        assert(sw_interpolate(&v)==v.prev+(int)((i<<15)/22491u));
        v.prev=20480;v.now=-20480;
        assert(sw_interpolate(&v)==v.prev-40960*(int)((i<<15)/22491u)/32768);
    }
    const int edges[]={INT_MIN,INT_MIN+1,-65537,-65536,-65535,-1,0,1,65535,65536,65537,INT_MAX};
    for(unsigned n=1;n<=16;n++){
        for(unsigned j=0;j<sizeof edges/sizeof edges[0];j++)
            assert(fm_trunc(edges[j],n)==edges[j]/(1<<n));
        for(int x=-65536;x<=65536;x++)assert(fm_trunc(x,n)==x/(1<<n));
    }
    // Previous split products at both signs and across low-bit carries.
    unsigned seed=421;
    for(unsigned i=0;i<1000000;i++){
        seed=1664525u*seed+1013904223u;
        int a=(int)(seed>>5)-67108864;
        seed=1664525u*seed+1013904223u;
        int b=(int)(seed>>5)-67108864;
        int h=a>>12,k=b>>12,x=a&4095,y=b&4095;
        assert(qm(a,b)==h*k*2+((h*y+x*k+((x*y)>>12)+1024)>>11));
        int c=b%402235;
        // The stress domain reaches +/-64 Q20 units. Widen the split
        // oracle's high term beyond the original board signal range.
        int64_t hi=(int64_t)h*c;
        assert(fx_product(a,c)==((hi+((x*c)>>12)+32)>>6));
        int f=b&32767;
        assert(cloud_mul(a,f)==(a>>15)*f+(((a&32767)*f+16384)>>15));
        int d=a%1048576;
        assert(native_weight(d,f)==(d>>10)*f+(((d&1023)*f+512)>>10));
    }
    puts("PASS all 22491 phases, signed division edges and residues, 1000000 matched product tuples");
}
#endif
int main(int argc,char **argv){
    assert(argc==2);
#ifdef CHECK_R4
    math_checks();
#endif
    apply();scan_library();
    FILE *f=fopen(argv[1],"wb");assert(f);
    unsigned frames=0;
#if defined(SWARA_F12_LIVE) || defined(CHECK_FINE_ONLY)
    const int first_mode=1;
#else
    const int first_mode=0;
#endif
    for(int classic=0;classic<2;classic++)for(int fine=first_mode;fine<2;fine++){
        for(int program=1;program<=FX_PITCH;program++){
            clear_all();factory_sound(0);
            filter_patch.on=classic;TEST_BOARD_MODE(fine);
            pair.motion.fx=(FxPatch){program,48,42,1};
            int side=0;
            for(int j=0;j<160;j++){
                if(j==3)play(53,110);
                if(j==44)play(69,118);
                if(j==67)stop(69);
                if(j==104)stop(53);
                filter_patch.cut=96+(j*7)%150;filter_patch.res=j%64;
                pair.motion.fx.x=(j*9+47)%128;
                pair.motion.fx.y=program==FX_LOOP?(j<44?0:63):(j*7+35)%64;
                space=(CloudPatch){84,127,(j*5)%128,j>=5 && j<153};
                midi_mod=j&127;
                int32_t pcm[512]={0};
                publish();app_audio(pcm,256);cloud_service();
                assert(!cloud_trip && !filter_trip && cloud_posted==cloud_done);
                if(j>4)assert(fx.unit.program==program && TEST_FINE_ACTIVE==fine);
                if(space.on)assert(cloud_busy);
                for(unsigned i=0;i<512;i+=2){
                    assert(abs(pcm[i])<32768 && abs(pcm[i+1])<32768);
                    if(j>=6 && j<153)side|=pcm[i]-pcm[i+1];
                    if(j>=154)assert(pcm[i]==pcm[i+1]);
                }
                assert(fwrite(pcm,sizeof pcm,1,f)==1);
                frames+=256;fm1_ms+=6;
            }
            assert(side && !cloud_busy);
            assert(fwrite(cloud_delay,sizeof cloud_delay,1,f)==1);
            assert(fwrite(cloud_low,sizeof cloud_low,1,f)==1);
            assert(fwrite(fx.dac.z,sizeof fx.dac.z,1,f)==1);
            assert(fwrite(&fx.dc,sizeof fx.dc,1,f)==1);
        }
    }
    assert(!fclose(f));
    printf("PASS %u stereo frames, %d active combinations, resonant sweeps, wet entry, bypass and stored tails\n",frames,(2-first_mode)*2*FX_PITCH);
}
