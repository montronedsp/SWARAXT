/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

#ifdef SWARA_F06
// Post-firmware Classic CV remainder (Q8) and percentage points from centre.
typedef struct { int16_t fine; int8_t track; uint8_t reserved; } Tone;
#ifdef SWARA_F07
#define TONE_INIT ,{0,0,0},0
#else
#define TONE_INIT ,{0,0,0}
#endif
#else
#define TONE_INIT
#endif
#ifdef SWARA_F08
typedef struct { uint8_t program,x,y,on; } FxPatch;
#define FX_INIT {1,64,0,0}
#define FX_FIELDS ,FX_INIT,120,0
#else
#define FX_FIELDS
#endif
typedef struct { int8_t amount; uint8_t source,destination; } Route;
typedef struct { uint8_t wave,rate,attack,mode,sync,division; } ModLfo;
typedef struct {
    uint8_t env1[4];
    ModLfo lfo[2];
    Route mod[12];
    uint8_t depth_env,depth_lfo;
    // Derived in foreground before publication. Zero selects free rate LUT.
    uint16_t increment[2];
    uint8_t cut,res,wheel,bend,pressure,cc[4],routed;
#ifdef SWARA_F05
    uint8_t lane[16],length,seq1,seq2,hit;
#endif
#ifdef SWARA_F06
    Tone tone;
#ifdef SWARA_F07
    uint16_t pitchWord;
#endif
#endif
#ifdef SWARA_F08
    FxPatch fx;
    uint8_t fx_tempo;
    uint32_t recall;
#endif
} ModPatch;
#ifdef SWARA_F05
#define LANE_INIT ,{0,0,0,0,15,15,15,15,12,12,12,12,4,4,4,4},16,0,0,0
#else
#define LANE_INIT
#endif

// Retain the F03-D keyboard response. Unassigned wheel and pitch bend
// keep the direct FM-1 performance controls until explicitly routed.
#define MOD_INIT {{0,50,20,60},{{1,80,0,0,0,3},{1,3,0,0,0,3}}, \
    {{0,0,4},{0,19,5},{0,19,2},{0,0,3},{0,1,8},{0,2,8},{0,21,2},{0,21,3}, \
     {63,20,1},{16,21,1},{0,8,6},{0,0,6}},0,0,{0,134},222,9,0,128,0,{0,0,0,0},0 LANE_INIT TONE_INIT FX_FIELDS}

// Only the foreground inspects the route list for ownership. Keep the
// canonical SWARA row IDs and publish the decisions with those exact rows.
enum { ROUTED_WHEEL=1, ROUTED_BEND=2, ROUTED_ADSR=4 };
static uint8_t mod_routing(const ModPatch *m){
    uint8_t flags=m->mod[11].amount?ROUTED_WHEEL:0;
    for(int i=0;i<12;i++){
        const Route *row=&m->mod[i];
        if(!row->amount)continue;
        if(row->source==6)flags|=ROUTED_WHEEL;
        if(row->source==8)flags|=ROUTED_BEND;
        if(row->destination==14 || row->destination>=19)flags|=ROUTED_ADSR;
    }
    return flags;
}

// 65536 * 40 / (20 MHz / 510) / 600 per tenth BPM, rounded once.
// With no sequencer the low 16 rate codes use 1..16 sixteenths.
static uint16_t mod_increment(const ModLfo *l,uint32_t bpm10){
    if(!l->sync && l->rate>=16)return 0;
    uint32_t num=(bpm10>9600?9600:bpm10)*17408u*(l->sync?8u:4u);
    uint32_t den=156250u*(l->sync?1u<<l->division:1u+l->rate);
    uint32_t inc=(num+den/2)/den;
    return (uint16_t)(inc?inc:1);
}
