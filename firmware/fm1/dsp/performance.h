// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// SWARA XT SequenceState Type 1. All pitch conversions and edits are foreground work.
#pragma once
#include "pitch_rom.h"
typedef struct {
    int32_t cv[16];
    int16_t degree[16];
    uint8_t type,ready,tuning,play;
} PitchLane;
typedef struct {uint16_t word;uint8_t midi;} TargetPitch;
enum { RANDOM_NOTES,RANDOM_VELOCITY,RANDOM_EVENTS,RANDOM_VALUE,RANDOM_ALL };
enum { MIDI_PITCH,LINEAR_PITCH,SCALE_PITCH,QUANT_PITCH };
static inline int bounded(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static inline void choose_pitch(PitchLane *lane,const Pattern *p,unsigned type){
    if(type==SCALE_PITCH && !(lane->ready&2)){
        for(int j=0;j<16;j++)lane->degree[j]=mapped_degrees[p->cell[j].note];
        lane->ready|=2;
    }else if((type&1) && !(lane->ready&1)){
        for(int j=0;j<16;j++)lane->cv[j]=p->cell[j].note*1024;
        lane->ready|=1;
    }
    lane->type=type;
}
static inline TargetPitch resolve_pitch(const PitchLane *lane,int j,int semis,int held){
    const ScaleRom *t=&scales[lane->tuning];
    if(lane->type==SCALE_PITCH){
        int degree=lane->degree[j]+(held?mapped_degrees[held]:0);
        return (TargetPitch){t->degrees[bounded(degree,t->low,t->high)-t->low],0};
    }
    int u=bounded(lane->cv[j]+semis*1024,0,127*1024);
    if(lane->type==LINEAR_PITCH)return (TargetPitch){(uint16_t)(((u<1024?1024:u)+4)/8),0};
    int a=0,b=t->count;
    while(a+1<b){
        int mid=(a+b)/2;
        if(t->cv[mid].start<=(unsigned)u)a=mid;else b=mid;
    }
    return (TargetPitch){t->cv[a].pitch,t->cv[a].note};
}
// JUCE Random's 48-bit LCG and bounded high product in 16-bit limbs.
// Bounds here never exceed 96*1024+1. No 64-bit support routines on PI32.
typedef struct {uint16_t a,b,c;} EditRandom;
static inline int draw(EditRandom *r,unsigned span){
    unsigned x=0xe66du*r->a+11u;
    unsigned y=0xe66du*r->b+0xdeecu*r->a+(x>>16);
    unsigned z=0xe66du*r->c+0xdeecu*r->b+5u*r->a+(y>>16);
    r->a=x;r->b=y;r->c=z;
    unsigned low=span&65535u,hi=span>>16;
    unsigned carry=(r->b*low>>16)+r->b*hi;
    return (int)(r->c*hi+((r->c*low+carry)>>16));
}
static void random_pattern(Pattern *p,PitchLane *lane,EditRandom *rng,int kind,int lower,int upper){
    int offsets[41],count=0;
    for(int n=lower;n<=upper;n++){
        int degree=(n+48)%12;
        if(degree==0 || degree==2 || degree==4 || degree==7 || degree==9)offsets[count++]=n;
    }
    int root=p->cell[0].note,base=lane->degree[0],previous=0;
    int u=(lane->ready&1)?lane->cv[0]:root*1024;
    int lo=bounded(u+lower*1024,1024,127*1024),hi=bounded(u+upper*1024,1024,127*1024);
    const ScaleRom *scale=&scales[lane->tuning];
    for(int logical=0;logical<16;logical++){
        int j=(p->rotation+logical)&15;
        Cell *a=&p->cell[j];
        if(kind==RANDOM_NOTES || kind==RANDOM_ALL){
            if(lane->type&1){
                lane->cv[j]=lo==hi?lo:lo+draw(rng,hi-lo+1);
                lane->ready|=1;
            }else if(lane->type==SCALE_PITCH){
                int first=scale->lower[-lower],last=scale->upper[upper];
                lane->degree[j]=bounded(base+first+draw(rng,last-first+1),-512,512);
                lane->ready|=2;
            }else a->note=bounded(root+offsets[draw(rng,count)],1,127);
        }
        if(kind==RANDOM_VELOCITY || kind==RANDOM_ALL)a->velocity=(1+draw(rng,7))*16;
        if(kind==RANDOM_EVENTS || kind==RANDOM_ALL){
            int start=logical==0 || logical==p->length;
            int gate=start || draw(rng,5)!=0;
            int tie=!start && gate && previous && draw(rng,8)==0;
            a->event=tie?SEQ_TIE:gate?SEQ_NOTE:SEQ_REST;
            previous=gate;
        }
        if(kind==RANDOM_VALUE || kind==RANDOM_ALL)a->cc=draw(rng,16);
    }
}
