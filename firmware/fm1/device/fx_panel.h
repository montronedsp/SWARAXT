/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * The SWARA XT program order and raw parameter domains. Off is a separate
 * bypass so an encoder sweep cannot lose the program or enable audio. */
#pragma once
typedef struct { const char *name,*one,*two,*detail; } FxLabel;
static const FxLabel fx_labels[]={
    {0,0,0,0},
    {"Distortion","FOLD","FUZZ","Fold / Fuzz"},
    {"Crush","RATE","BITS","Decimation / Bits"},
    {"Comb +","TIME","FDBK","Time / Feedback"},
    {"Comb -","TIME","FDBK","Time / Feedback"},
    {"Ring Mod","FREQ","MIX","Frequency / Mix"},
    {"Delay","TIME","AMT","Time / Amount"},
    {"Delay FB","TIME","AMT","Time / Amount"},
    {"Delay Dub","TIME","AMT","Time / Amount"},
    {"Crush Delay FB","TIME","AMT","Time / Amount"},
    {"Crush Delay Dub","TIME","AMT","Time / Amount"},
    {"Delay 1/16","FDBK","AMT","Feedback / Amount"},
    {"Delay 1/12","FDBK","AMT","Feedback / Amount"},
    {"Delay 1/8","FDBK","AMT","Feedback / Amount"},
    {"Delay 3/16","FDBK","AMT","Feedback / Amount"},
    {"Looper","TIME","MODE","Time / Pitch on play"},
    {"Pitch","PITCH","MIX","Pitch / Mix"}
};
_Static_assert(sizeof fx_labels/sizeof *fx_labels==FX_PITCH+1,"FX panel");
static void fx_edit(const int *d){
    FxPatch *p=&pair.motion.fx;
    p->program=limit((int)p->program+d[0],FX_DIST,FX_PITCH);
    p->x=vary(p->x,d[1],127);
    if(p->program==FX_LOOP && d[2])p->y=d[2]>0?63:0;
    else p->y=vary(p->y,d[2],63);
#if defined(SWARA_F09) && !defined(SWARA_F12_LIVE)
    if(d[3]){
        int mode=vary(p->on+fine_select,d[3],2);
        fine_select=mode==2;
        p->on=mode!=0;
    }
#else
    p->on=vary(p->on,d[3],1);
#endif
}
static void fx_strip(const char **labels,const char **v,char buf[4][6]){
    FxPatch p=pair.motion.fx;
    const FxLabel *l=&fx_labels[p.program];
    labels[0]="PROG";labels[1]=l->one;labels[2]=l->two;labels[3]="FX";
    number(buf[0],p.program);number(buf[1],p.x);number(buf[2],p.y);
    v[0]=buf[0];v[1]=buf[1];v[2]=buf[2];v[3]=p.on?"On":"Off";
#ifdef SWARA_F12_LIVE
    if(p.on)v[3]="Fine";
#ifdef SWARA_F12_MODES
    if(p.on && delay_program(p.program))v[3]=delay_legacy?"LEG":"HD";
#endif
#elif defined(SWARA_F09)
    if(p.on)v[3]=fine_select?"Fine":"Orig";
#endif
    if(p.program==FX_LOOP){
        labels[1]=p.y>=32?"PITCH":"TIME";
        v[2]=p.y>=32?"Play":"Rec";
    }
}
static void fx_title(unsigned state){
    FxPatch p=pair.motion.fx;
    const FxLabel *l=&fx_labels[p.program];
    const felucca_font_t *size=text_w(&FONT_L,l->name)<=232?&FONT_L:&FONT_S;
    center(0,size==&FONT_L?0:8,240,size,l->name,AMBER);
    const char *detail=l->detail;
    if(p.program==FX_LOOP && p.on && state){
        detail=state==LOOP_EMPTY?"Empty / turn K3 left":state==LOOP_WRITING?"Recording":
               state==LOOP_HELD?"Held / K3 to record":"Replaying";
    }
    center(0,37,240,&FONT_S,detail,C_WHITE);
}
static void fx_help(void){
    FxPatch p=pair.motion.fx;
    const char *hint=!p.on?"Bypass  /  K4 On":p.program==FX_LOOP?"Loop in RAM":
        p.program>=FX_16 && p.program<=FX_3_16?"Tempo sync":"Matrix  FX1 / FX2";
#ifdef SWARA_F12_LIVE
    if(p.program!=FX_LOOP || !p.on)hint=p.on?"44.1k / SELECT Rev":"K4 Fine / SELECT Rev";
#ifdef SWARA_F12_MODES
    if(delay_program(p.program))hint=delay_legacy?"Legacy / SEL for HD":"HD / SEL for Legacy";
#endif
#elif defined(SWARA_F09)
    if(!p.on)hint="K4 Off / Orig / Fine";
    else if(p.program!=FX_LOOP)hint=fine_select?"44.1k / SELECT Rev":"K4 Fine / SELECT Rev";
#endif
#ifdef SWARA_F12
    if(filter_trip)hint=classic_running?"Panic / GLO K1 Dry":"Release / K4 Off";
#else
    if(filter_trip)hint=classic_running?"Panic / Filter Dry":"Release / K4 Off";
#endif
    center(0,12,240,&FONT_S,hint,C_WHITE);
}
