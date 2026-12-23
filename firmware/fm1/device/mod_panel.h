/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * The patch stores SWARA IDs. Skip absent external CV, unbound operators
 * and sequencer lanes in the encoder list instead of remapping those IDs. */
static const char *const source_text[32]={
#ifdef SWARA_F05
    "LFO1","LFO2","Seq","Seq1","Seq2","Step","Wheel","Press","Bend","Full",0,0,0,0,
#else
    "LFO1","LFO2","Mask",0,0,0,"Wheel","Press","Bend","Full",0,0,0,0,
#endif
    "CC16","CC17","CC2","CC4","Noise",
#ifdef SWARA_F12
    "Filt","Amp",
#else
    "Env1","Env2",
#endif
    "Vel","Rand","Note","Gate",
    "Audio",0,0,"4","8","16","32"};
static const char *source_label(unsigned s){
    return s==10?"CV1":s==11?"CV2":source_text[s];
}
static const char *const dest_text[27]={
    "Cut","VCA","Tmb1","Tmb2","Osc1","Osc2","Pitch","Fine","Mix","Noise","Sub","Res",
#ifdef SWARA_F08
    "FX1","FX2",
#else
    0,0,
#endif
    "BothA","LFO1","LFO2","Trig1","Trig2","Atk1","Dec1","Sus1","Rel1","Atk2","Dec2","Sus2","Rel2"};
static const char *const mod_wave[]={
    "Tri","Sqr","S&H","Ramp","Step","W1","W2","W3","W4","W5","W6","W7","W8",
    "W9","W10","W11","W12","W13","W14","W15","W16"};
static const char *const mode_text[]={"Free","Key","Loop","Once"};
static const char *const beat_text[]={"1/32","1/16","1/8","1/4","1/2","1 bar","2 bar","4 bar"};
static uint8_t slot;
static uint32_t motion_edit;
static int motion_page(int p){return p>=MATRIX && p<=TIMING;}
static uint8_t route_turn(const char *const *names,int n,int value,int delta){
    while(delta){
        int next=value+(delta>0?1:-1);
        if(next<0 || next>=n)break;
        value=next;
        if(names[value])delta+=delta>0?-1:1;
    }
    return (uint8_t)value;
}
static void edit_motion(int p,int select,int *d){
    ModPatch *m=&pair.motion;
    if(!(d[0] || d[1] || d[2] || d[3] || (p==MATRIX && select)))return;
    if(board_page(p)){
        m->depth_env=vary(m->depth_env,d[2],63);
#ifndef SWARA_F07
        if(p==FILTER)
#endif
        {m->depth_lfo=vary(m->depth_lfo,d[3],63);d[3]=0;}
        d[2]=0;
    }else if(p==MATRIX){
        slot=vary(slot,d[0]+select,11);
        Route *r=&m->mod[slot];
        r->source=route_turn(source_text,32,r->source,d[1]);
        r->destination=route_turn(dest_text,27,r->destination,d[2]);
        if(source_text[r->source])r->amount=(int8_t)limit((int)r->amount+d[3],-63,63);
    }else if(p==ENV1){
        for(int i=0;i<4;i++)m->env1[i]=vary(m->env1[i],d[i],127);
    }else if(p==LFO1 || p==LFO2){
        ModLfo *l=&m->lfo[p-LFO1];
        l->wave=vary(l->wave,d[0],20);
        if(l->sync)l->division=vary(l->division,d[1],7);
        else l->rate=vary(l->rate,d[1],127);
        l->attack=vary(l->attack,d[2],127);
        l->mode=vary(l->mode,d[3],3);
    }else if(p==TIMING){
        for(int i=0;i<2;i++){
            m->lfo[i].sync=vary(m->lfo[i].sync,d[2*i],1);
            m->lfo[i].division=vary(m->lfo[i].division,d[2*i+1],7);
        }
    }else if(p!=ENV2)return;
    ++motion_edit;
}
static void motion_strip(int p,const char **labels,const char **v,char buf[4][6]){
    const ModPatch *m=&pair.motion;
    if(board_page(p)){
        labels[2]="ENV1";number(buf[2],m->depth_env);v[2]=buf[2];
#ifndef SWARA_F07
        if(p==FILTER)
#endif
        {labels[3]="LFO2";number(buf[3],m->depth_lfo);v[3]=buf[3];}
    }else if(p==MATRIX){
        const Route *r=&m->mod[slot];
        labels[0]="SLOT";labels[1]="FROM";labels[2]="TO";labels[3]="AMT";
        number(buf[0],slot+1);v[0]=buf[0];v[1]=source_label(r->source);v[2]=dest_text[r->destination];
        buf[3][0]=r->amount<0?'-':'+';
        number(buf[3]+1,r->amount<0?-r->amount:r->amount);v[3]=buf[3];
    }else if(p==ENV1){
        labels[0]="ATK";labels[1]="DEC";labels[2]="SUS";labels[3]="REL";
        for(int i=0;i<4;i++){number(buf[i],m->env1[i]);v[i]=buf[i];}
    }else if(p==LFO1 || p==LFO2){
        const ModLfo *l=&m->lfo[p-LFO1];
        labels[0]="WAVE";labels[1]=l->sync?"BEAT":l->rate<16?"16ths":"RATE";labels[2]="ATK";labels[3]="MODE";
        v[0]=mod_wave[l->wave];v[3]=mode_text[l->mode];
        number(buf[1],l->rate<16?l->rate+1:l->rate);
        v[1]=l->sync?beat_text[l->division]:buf[1];
        number(buf[2],l->attack);v[2]=buf[2];
    }else if(p==TIMING){
        labels[0]="LFO1";labels[1]="DIV1";labels[2]="LFO2";labels[3]="DIV2";
        for(int i=0;i<2;i++){
            v[2*i]=m->lfo[i].sync?"Sync":"Rate";
            v[2*i+1]=beat_text[m->lfo[i].division];
        }
    }
}
#ifdef SWARA_SCHED_TRACE
#include "schedule_panel.h"
#endif
#ifdef SWARA_F12_RC
static void timing_peak(int y,const char *label,uint32_t ticks,uint16_t colour){
    char line[24];
    memcpy(line,label,8);
    if(ticks)format_peak(line,ticks);
    else memcpy(line+8,"--",3);
    center(0,y,240,&FONT_S,line,colour);
}
#endif
static void motion_title(int p){
#ifdef SWARA_SCHED_TRACE
    if(p==TIMING && trace_page){trace_rows(0);return;}
#endif
    const ModPatch *m=&pair.motion;
    if(p==TIMING){
#ifdef SWARA_F12_RC
        timing_peak(8,"ISR max ",peak_ticks,AMBER);
        timing_peak(33,"End max ",cloud_span,C_WHITE);
#elif defined(DINGHY_HOST)
        center(0,8,240,&FONT_S,"Hardware timer only",AMBER);
        center(0,33,240,&FONT_S,"No device reading",C_WHITE);
#else
        uint32_t ticks=peak_ticks;
        char line[24]="ISR max ";
        format_peak(line,ticks);
        center(0,8,240,&FONT_S,line,AMBER);
#ifdef SWARA_F09
        if(!missed && space.on && cloud_span){
            char span[24]="End max ";
            format_peak(span,cloud_span);
            center(0,33,240,&FONT_S,span,C_WHITE);
        }else
#endif
        center(0,33,240,&FONT_S,missed?"Overrun":ticks>=69660u?"Over half budget":"Below half budget",C_WHITE);
#endif
    }else if(p==MATRIX){
        const Route *r=&m->mod[slot];
        center(0,7,98,&FONT_S,source_label(r->source),C_WHITE);
        center(98,7,44,&FONT_S,"->",AMBER);
        center(142,7,98,&FONT_S,dest_text[r->destination],C_WHITE);
        center(0,32,240,&FONT_S,!source_text[r->source]?"CV off / turn K2":slot==11?"Scaled by CC1":r->destination==1?"VCA multiply":
            r->destination==17 || r->destination==18?"Edge trigger":r->amount?"Active":"Off",AMBER);
    }else if(p==ENV1 || p==ENV2){
        const SwControls *c=&mono.patch;
        const uint8_t amp[]={c->attack,c->decay,c->sustain,c->release};
        const uint8_t *a=p==ENV1?m->env1:amp;
        for(int i=0;i<4;i++){
            int h=1+44*a[i]/127;
            cv_rect(19+i*60,50-h,22,h,AMBER);
        }
    }else{
        const ModLfo *l=&m->lfo[p-LFO1];
        center(0,6,240,&FONT_S,mod_wave[l->wave],AMBER);
        center(0,32,240,&FONT_S,l->mode==0?"Free phase":l->mode==1?"Restart on key":
            l->mode==2?(p==LFO1?"Loop ENV 1":"Loop ENV 2"):"One shot",C_WHITE);
    }
}
static void motion_help(int p){
#ifdef SWARA_F12_LIVE
    if(p==ENV1 || p==ENV2){
        static const char *const speeds[]={"1x","2x","4x","8x"};
        cv_text(8,16,&FONT_S,"SELECT SPEED",AMBER);
        for(unsigned i=0;i<4;i++){
            int x=114+30*i;
            if(i==envelope_speed)cv_rect(x,11,26,26,AMBER);
            center(x,16,26,&FONT_S,speeds[i],i==envelope_speed?INK:C_WHITE);
        }
        return;
    }
#endif
#ifdef SWARA_SCHED_TRACE
    if(p==TIMING && trace_page){trace_rows(1);return;}
#endif
#ifdef SWARA_F12_RC
    if(p==TIMING){
        timing_peak(2,"Wet max ",cloud_peak,C_WHITE);
        if(!missed && !filter_trip && !cloud_trip)
            center(0,25,240,&FONT_S,"No faults",C_WHITE);
        if(missed)center(0,25,80,&FONT_S,"OVERRUN",AMBER);
        if(filter_trip)center(80,25,80,&FONT_S,"LOAD",AMBER);
        if(cloud_trip)center(160,25,80,&FONT_S,cloud_trip==WET_LATE?"WET LAG":
                             cloud_trip==WET_WORK?"WET CPU":"WET ISR",AMBER);
        return;
    }
#elif defined(SWARA_F09) && !defined(DINGHY_HOST)
    if(p==TIMING){
        char line[24]="Wet max ";
        format_peak(line,cloud_peak);
        center(0,12,240,&FONT_S,line,C_WHITE);
        return;
    }
#endif
    const char *hint=p==TIMING?"Clock division":p==MATRIX?"SELECT  Slot / 12":
#ifdef SWARA_F12
        p==ENV1?"ENV1  Filter / ADSR":p==ENV2?"ENV2  Amp / ADSR":
#else
        p==ENV1?"ENV 1 / RAM":p==ENV2?"ENV 2 / RAM":
#endif
        pair.motion.lfo[p-LFO1].wave==4?
#ifdef SWARA_F05
        "Pattern lane":
#else
        "Initial step lane":
#endif
        "Sync on TIMING";
    center(0,12,240,&FONT_S,hint,C_WHITE);
}
