// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "shruthi_core.h"
#include "shruthi_tables.h"
static uint8_t user[129*8+1],syncin[40],syncout[40],audio[40];
static unsigned noise(unsigned seed){
    sh_osc osc={0};sh_random_seed(seed);sh_osc_reset(&osc);syncin[0]=1;osc.parameter=81;
    unsigned checksum=0;
    for(int b=0;b<16384;b++){
        sh_osc_render(&osc,SH_WAVE_FILTERED_NOISE,69,188242,syncin,syncout,audio);
        syncin[0]=0;
        for(unsigned j=0;j<40;j++)checksum=checksum*31u+audio[j];
    }
    return checksum;
}
int main(void){
    setbuf(stdout,NULL);
    memcpy(user,wav_res_waves,129*8);
    unsigned a=noise(0x1234),b=noise(0x5555),c=noise(0x1234);
    assert(a!=b && a==c);
    printf("3 x 655360 noise samples, seed replay OK %u %u %u\n",a,b,c);
    int cases=0;
    for(int n=0;n<128;n++){
        unsigned oct=0;int p=n-116;
        while(p<0){p+=12;oct++;}
        unsigned inc=((unsigned)lut_res_oscillator_increments[p*8]<<8)>>oct;
        for(int shape=1;shape<=34;shape++)for(int param=0;param<=127;param+=127){
            sh_osc o={0};sh_osc_reset(&o);o.user_wt=user;o.parameter=param;o.secondary_parameter=63;
            for(int j=0;j<12;j++)sh_osc_render(&o,shape,n,inc,syncin,syncout,audio);
            cases++;
        }
    }
    printf("C core only %d bounded oscillator runs\n",cases);
    for(int v=0;v<=127;v++){
        sh_env e;sh_env_init(&e);sh_env_update(&e,v,v,64,v);sh_env_trigger(&e,0);
        unsigned len=(65536u+e.phase_increment-1u)/e.phase_increment;
        unsigned prev=0;
        for(unsigned i=0;i<len;i++){
            unsigned val=sh_env_render(&e);
            assert(val>=prev);prev=val;
        }
        assert(e.stage==1);
        for(unsigned i=0;i<len;i++)sh_env_render(&e);
        assert(e.stage==2 && sh_env_render(&e)==128);
        sh_env_trigger(&e,3);
        prev=255;
        for(unsigned i=0;i<len;i++){
            unsigned val=sh_env_render(&e);assert(val<=prev);prev=val;
        }
        assert(e.stage==4 && !prev);
        if(v==0||v==64||v==127)printf("AD/R index %d duration %u control ticks per stage\n",v,len);
    }
    sh_lfo l={0};sh_lfo_reset(&l);sh_lfo_update(&l,SH_LFO_SQUARE,256,0,0);
    for(int i=1;i<=65536;i++){sh_lfo_render(&l);assert(l.phase==(uint16_t)(i*256));}
    puts("PASS 128 envelopes and 256 LFO periods");
}
