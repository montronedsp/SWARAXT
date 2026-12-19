// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "dual.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const int notes[]={36,57,69,84};
    FILE *f=fopen("f02-legacy.bin","wb");assert(f);
    for(int id=0;id<13;id++){
        SwControls c=SW_DEFAULTS;
        SwVoice v=SW_INIT;
        DualPatch p=DUAL_INIT;
        dual_reset();
        if(id==12){
            p.balance=32;p.sub=64;c.sustain=100;c.release=40;
        }else{
            p.shape[0]=1+id/4;p.shape[1]=0;
        }
        for(int b=0;b<1600;b++){
            if(b==8){c.note=notes[id%4];c.gate=1;c.strike++;}
            if(b==1000)c.gate=0;
            uint8_t bytes[40];
            dual_block(&v,&c,&p,0,bytes);
            assert(fputc(v.vca,f)!=EOF && fwrite(bytes,1,40,f)==40);
        }
    }
    assert(!fclose(f));
    f=fopen("f02-pitch.pcm","wb");assert(f);
    for(int note=1;note<=127;note++){
        SwControls c=SW_DEFAULTS;
        SwVoice v=SW_INIT;
        DualPatch p=DUAL_INIT;
        DualAudio audio=DUAL_AUDIO_INIT;
        dual_reset();
        c.note=note;c.gate=1;
        for(int sec=0;sec<3;sec++){
            int16_t buf[44100];
            for(int i=0;i<44100;i++)buf[i]=(int16_t)dual_frame(&v,&c,&p,0,&audio);
            if(sec)assert(fwrite(buf,2,44100,f)==44100);
        }
    }
    assert(!fclose(f));
}
