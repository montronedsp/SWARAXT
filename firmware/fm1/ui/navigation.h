// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
enum Page {HOME,
#ifdef SWARA_F12
           MIX,OSC1,OSC2,
#else
           OSC1,OSC2,MIX,
#endif
           FILTER,VOICE,MATRIX,ENV1,ENV2,LFO1,LFO2,TIMING,
           ARP,
#if defined(SWARA_F07) && defined(SWARA_F12_RC)
           RANDOMIZE,
#endif
           STEPS,CLOCK,PLAYMODE,
#ifdef SWARA_F07
#ifndef SWARA_F12_RC
           RANDOMIZE,
#endif
           PITCHPAGE,ROUTING,
#endif
           GLOBAL,
#ifdef SWARA_F12
           G_MIDI,G_CLOCK,
#endif
           PANIC,LOAD,SAVE,DISCARD,FX,PAGES};
enum Button {B_HOME,B_EDIT,B_ENV,B_LFO,B_ARP,B_SEQ,B_GLO,B_PLAY,B_REC,B_SAVE,B_DOWN,B_UP,B_SEL,B_FX};
typedef struct {int page,last[7];} Nav;
#if defined(SWARA_F07) && defined(SWARA_F12_RC)
#define SEQ_FIRST RANDOMIZE
#else
#define SEQ_FIRST STEPS
#endif
static const int first[]={HOME,1,ENV1,LFO1,ARP,SEQ_FIRST,GLOBAL};
static const int count[]={1,6,2,3,1,GLOBAL-SEQ_FIRST,LOAD-GLOBAL};
static int family(int p){
    for(int i=1;i<=B_GLO;i++)if(p>=first[i] && p<first[i]+count[i])return i;
    return B_HOME;
}
static int turn_page(Nav *n,int delta){
    int f=family(n->page);
    if(!f && n->page!=HOME)return n->page;
#ifdef SWARA_F12
    if(!f){f=B_EDIT;n->last[f]=(delta>0?OSC1:MIX)-first[f];}
#else
    if(!f) {f=B_EDIT;n->last[f]=delta>0?0:count[f]-1;}
#endif
    else n->last[f]=(n->page-first[f]+delta+count[f])%count[f];
    return first[f]+n->last[f];
}
static int navigate(Nav *n,int b){
    if(b==B_HOME)return HOME;
#ifdef SWARA_F12_RC
    if(b==B_SEQ && family(n->page)!=B_SEQ){n->last[B_SEQ]=0;return SEQ_FIRST;}
#endif
#ifdef SWARA_F12
    if(b==B_GLO && family(n->page)!=B_GLO){n->last[B_GLO]=0;return GLOBAL;}
    if(b==B_ENV && family(n->page)!=B_ENV){
        n->last[B_ENV]=ENV2-first[B_ENV];return ENV2;
    }
#endif
    if(b==family(n->page))return turn_page(n,1);
    return first[b]+n->last[b];
}
