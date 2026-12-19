// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "swara.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

int main(void) {
    double worst=0;
    FILE *pitches=fopen("steps.csv","w");
    assert(pitches);
    for(unsigned n=0;n<16384;n++){
        uint32_t step=sw_step(n);
        double hz=step*(20000000./510.)/4294967296.;
        double cents=1200*log2(hz/440.)-(n/128.-69.)*100.;
        if(!(n&127))fprintf(pitches,"%u,%.9f,%.6f\n",n>>7,hz,cents);
        if(fabs(cents)>worst)worst=fabs(cents);
    }
    fclose(pitches);
    printf("pitch worst %.6f cents over 16384 pitches\n",worst);
    const int notes[]={36,57,69,84};
    for(int k=0;k<4;k++){
        char name[64];
        snprintf(name,sizeof name,"raw-%d.bin",notes[k]);
        FILE *out=fopen(name,"wb");
        assert(out);
        SwControls c=SW_DEFAULTS;
        SwVoice v=SW_INIT;
        for(int b=0;b<1600;b++){
            if(b==8){c.note=notes[k];c.gate=1;c.strike++;}
            if(b==1000)c.gate=0;
            sw_control(&v,&c,0);
            fputc(v.vca,out);
            for(int i=0;i<40;i++)fputc(sw_raw(&v)+128,out);
        }
        assert(v.stage==SW_DEAD);
        assert(fclose(out)==0);
    }
    FILE *p=fopen("output.pcm","wb");
    assert(p);
    for(int k=0;k<4;k++){
        SwControls c=SW_DEFAULTS;
        SwVoice v=SW_INIT;
        unsigned count=0;
        for(int i=0;i<71972;i++){
            if(count==320){c.note=notes[k];c.gate=1;c.strike=1;}
            if(count==40000)c.gate=0;
            count+=(v.clock+20000>=22491);
            int16_t sample=(int16_t)sw_frame(&v,&c,0);
            assert(fwrite(&sample,2,1,p)==1);
        }
    }
    assert(fclose(p)==0);
    p=fopen("pitch.pcm","wb");assert(p);
    for(int n=1;n<128;n++){
        SwControls c=SW_DEFAULTS;
        SwVoice v=SW_INIT;
        c.note=n;c.gate=1;
        for(int sec=0;sec<3;sec++){
            int16_t buf[44100];
            for(int i=0;i<44100;i++)buf[i]=(int16_t)sw_frame(&v,&c,0);
            if(sec)assert(fwrite(buf,2,44100,p)==44100);
        }
    }
    assert(fclose(p)==0);
    return worst>=1;
}
