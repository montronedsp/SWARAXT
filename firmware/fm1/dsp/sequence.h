/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * FM-1 scheduling adapted from SWARA Part, GrooveClock and Shruthi.
 * Original musical algorithms copyright 2009-2014 Emilie Gillet. */
#pragma once
#include <stdint.h>
#include "sequence_rom.h"
enum { SEQ_NOTE, SEQ_REST, SEQ_TIE };
enum { TRANSPORT_FREE, TRANSPORT_NOTE, TRANSPORT_JAM };
typedef struct { uint8_t note,event,velocity,cc; } Cell;
typedef struct {
    Cell cell[16];
    uint8_t length,rotation,division,gate,swing,groove;
    uint8_t direction,octaves,rhythm,mode;
} Pattern;
static const uint8_t pulses[]={96,48,32,24,16,12,8,6,4,3,2,1};
// Part::init_sequence, with the original velocity fields and controller lane.
#define INIT_PATTERN {{{48,0,112,0},{48,2,80,0},{60,0,80,0},{60,2,80,0}, \
    {48,0,112,15},{48,2,80,15},{60,0,80,15},{60,1,80,15}, \
    {48,0,112,12},{48,2,80,12},{60,0,80,12},{60,2,80,12}, \
    {48,0,112,4},{48,1,80,4},{60,0,112,4},{60,1,80,4}},16,0,7,50,0,0,0,1,1,0}

typedef struct { uint8_t note,velocity; } ChordKey;
typedef struct { uint8_t count,arp; ChordKey key[8]; } Chord;
static inline uint8_t seq_fold(int n){
    while(n<0)n+=12;
    while(n>127)n-=12;
    return (uint8_t)n;
}
typedef struct {
    unsigned period,opening,loop;
    uint8_t weight[16],duration;
} Groove;
static inline void groove_config(Groove *g,const Pattern *p){
    unsigned sum=0;
    for(int i=0;i<16;i++){
        int product=feel[p->groove][i]*p->swing;
        g->weight[i]=(uint8_t)(128+(product>=0?product/512:-((-product+511)/512)));
        if(i<p->length)sum+=g->weight[i];
    }
    g->duration=pulses[p->division];
    g->period=g->duration*p->length;
    g->loop=sum*g->duration;
    g->opening=g->loop+g->weight[15]-g->weight[p->length-1];
}
typedef struct {
    uint32_t left,rem,strike;
    uint16_t tick,gate;
    uint8_t loop,head,note,velocity,active,hit,previous,bass;
    int8_t cursor,octave,direction,transpose;
} Player;
static inline void seq_start(Player *s,const Pattern *p,const Chord *ch,unsigned strike){
    Player zero={0};
    *s=zero;s->head=255;s->strike=strike;
    s->direction=p->direction==1?-1:1;
    if(s->direction<0){s->cursor=(int)ch->count-1;s->octave=p->octaves-1;}
}
// Rational, tempo-preserving HostTimeline. Weight belongs to the gap AFTER
// this pulse. Opening entry 15 replaces the preceding last step only once.
// Split before multiplying by period to keep every product below 2^32.
// Round to nearest frame with a carried remainder, including across cycles.
static inline unsigned seq_gap(Player *s,const Pattern *p,const Groove *g,unsigned quarter){
    unsigned i=s->tick?(s->tick-1)/g->duration:s->loop?p->length-1:15;
    unsigned units=s->loop?g->loop:g->opening;
    unsigned a=quarter*g->weight[i];
    unsigned b=(a%units)*g->period;
    unsigned beats=(a/units)*g->period+b/units;
    unsigned denom=24*units;
    if(!s->tick && !s->loop)s->rem=denom/2;
    unsigned next=s->rem+(beats%24)*units+b%units;
    s->rem=next%denom;
    if(++s->tick==g->period){
        s->tick=0;
        // A whole cycle is an integral number of 24ths of a quarter.
        if(!s->loop)s->rem=((s->rem+units/2)/units)*g->loop;
        s->loop=1;
    }
    return beats/24+next/denom;
}
static inline void seq_arp(Player *s,const Pattern *p,const Chord *ch,unsigned random,int duo){
    int n=ch->count,range=p->octaves;
    if(n==1 && range==1){s->cursor=0;s->octave=0;}
    else if(p->direction==3){
        s->octave=(random&15)%range;
        s->cursor=(random>>4)%n;
    }else{
        // Part::ClockArpeggiator reflects the cursor without repeating endpoints.
        for(;;){
            if(s->cursor>=n || s->cursor<0){
                s->octave+=s->direction;
                s->cursor=s->direction>0?0:n-1;
            }
            if(s->octave>=0 && s->octave<range)break;
            s->octave=s->direction>0?0:range-1;
            if(p->direction!=2)break;
            s->direction=-s->direction;
            s->cursor=s->direction>0?1:n-2;
            s->octave=s->direction>0?0:range-1;
        }
    }
    ChordKey k=ch->key[s->cursor];
    uint8_t note=seq_fold(k.note+12*s->octave);
    s->bass=duo && s->previous && s->previous!=note?note:0;
    s->note=s->bass?s->previous:note;
    s->previous=note;
    s->velocity=k.velocity;
    s->cursor+=s->direction;
    ++s->strike;s->active=1;
}
static inline void seq_pulse(Player *s,const Pattern *p,const Chord *ch,unsigned random,int duo){
    unsigned duration=pulses[p->division],pos=s->tick/duration;
    if(s->tick%duration==0){
        s->head=(pos+p->rotation)&15;
        const Cell *cell=&p->cell[s->head];
        unsigned next=((pos+1==p->length?0:pos+1)+p->rotation)&15;
        s->hit=p->rhythm<15?(arp_bits[p->rhythm]>>pos)&1:cell->event==SEQ_NOTE;
        unsigned length=(duration*p->gate+99)/100;
        if(ch->arp){
            if(ch->count && s->hit){
                seq_arp(s,p,ch,random,duo);
                s->gate=length;
            }
            if(ch->count && p->rhythm==15 && p->cell[next].event==SEQ_TIE)
                s->gate+=duration;
        }else if(cell->event==SEQ_REST){
            s->gate=0;
        }else{
            if(p->mode==TRANSPORT_FREE)s->transpose=0;
            else if(ch->count)s->transpose=(int)ch->key[ch->count-1].note-60;
            s->note=seq_fold(cell->note+s->transpose);
            if(cell->event==SEQ_NOTE || !s->active){
                ++s->strike;s->velocity=cell->velocity;
            }
            s->active=1;s->bass=0;
            // Keep the gate across a tie even at short gate percentages.
            s->gate=p->cell[next].event==SEQ_TIE?duration:length;
        }
    }
    if(!s->gate)s->active=0;
    else --s->gate;
}
