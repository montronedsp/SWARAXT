/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * The approved Amber strip. Keep the hardware setup in GLOBAL.
 * Voice edits are volatile and never mark the six-byte setup dirty. */
#ifdef SWARA_F02
#include "dual_panel.h"
#endif
static void voice_edit(const int *d) {
    SwControls *c=&mono.patch;
#ifdef SWARA_F02
    if(dual_page(nav.page)) return;
#endif
    if(nav.page==OSC1) {
        c->timbre=(uint8_t)limit((int)c->timbre+d[1],0,127);
        c->range=(int8_t)limit((int)c->range+d[2],-24,24);
    } else if(nav.page==ENV2) {
        c->attack=(uint8_t)limit((int)c->attack+d[0],0,127);
        c->decay=(uint8_t)limit((int)c->decay+d[1],0,127);
        c->sustain=(uint8_t)limit((int)c->sustain+d[2],0,127);
        c->release=(uint8_t)limit((int)c->release+d[3],0,127);
#ifndef SWARA_F07
    } else if(nav.page==HOME) {
        c->timbre=(uint8_t)limit((int)c->timbre+d[3],0,127);
#endif
    }
}
static uint32_t sound_strip_key(uint32_t p,uint32_t setup) {
    const SwControls *c=&mono.patch;
    /* ENV2 (8) is the only page ending in 8 hex. Four 7-bit values fit. */
    if(p==ENV2)return p | (uint32_t)c->attack<<4 | (uint32_t)c->decay<<11 |
                    (uint32_t)c->sustain<<18 | (uint32_t)c->release<<25;
#ifndef SWARA_F02
    if(p==OSC1)return p | (uint32_t)c->timbre<<5 | (uint32_t)(24+c->range)<<12;
#endif
#ifndef SWARA_F07
    if(p==HOME)return setup | (uint32_t)c->timbre<<21;
#endif
#ifdef SWARA_SCHED_REDRAW
    if(p==TIMING){
        const ModLfo *l=pair.motion.lfo;
        return p | (unsigned)l[0].sync<<5 | (unsigned)l[0].division<<6 |
                   (unsigned)l[1].sync<<9 | (unsigned)l[1].division<<10;
    }
#else
    if(p==TIMING)return p | (peak_ticks/24u)<<5 | (missed?0x80000000u:0);
#endif
    return setup;
}
static void sound_strip(uint32_t p,const char **labels,const char **v,char buf[4][6]) {
    const SwControls *c=&mono.patch;
#ifndef SWARA_F07
    if(p==HOME){
        labels[3]="TMB"; number(buf[3],c->timbre);v[3]=buf[3];
    }else
#endif
    if(p==OSC1){
        labels[0]="WAVE";labels[1]="TMB";labels[2]="SEMI";labels[3]="MIX";
        number(buf[1],c->timbre);
        buf[2][0]=c->range<0?'-':'+';
        number(buf[2]+1,c->range<0?-c->range:c->range);
        v[0]="Saw";v[1]=buf[1];v[2]=buf[2];v[3]="--";
    }else if(p==ENV2){
        labels[0]="ATK";labels[1]="DEC";labels[2]="SUS";labels[3]="REL";
        number(buf[0],c->attack);number(buf[1],c->decay);
        number(buf[2],c->sustain);number(buf[3],c->release);
        for(unsigned j=0;j<4;++j)v[j]=buf[j];
    }
}
static void format_peak(char line[24],uint32_t ticks){
    char *q=line+8;
    uint32_t us=ticks/24u;
    if(us>99999u)us=99999u;
    if(us>=10000u)*q++=(char)('0'+us/10000u);
    if(us>=1000u)*q++=(char)('0'+us/1000u%10u);
    if(us>=1000u && us%1000u<100u)*q++='0';
    if(us>=1000u && us%1000u<10u)*q++='0';
    q=number(q,us%1000u);
    *q++=' ';*q++='u';*q++='s';*q=0;
#ifdef SWARA_F03
    // Floor the percentage so 50% coincides with the half-period gate.
    if(ticks<=139320u){
        *q++=' ';
        q=number(q,ticks*100u/139320u);
        *q++='%';*q=0;
    }
#endif
}
static void timing_strip(void) {
    cv_begin(240,64,TILE);
#ifdef DINGHY_HOST
    center(0,10,240,&FONT_S,"Hardware timer only",AMBER);
    center(0,35,240,&FONT_S,"No device reading",C_WHITE);
#else
    uint32_t ticks=peak_ticks;
    char line[24]="ISR max ";
    format_peak(line,ticks);
    center(0,10,240,&FONT_S,line,AMBER);
    center(0,35,240,&FONT_S,missed?"Overrun":ticks>=69660u?"Over half budget":"Below half budget",C_WHITE);
#endif
    cv_blit(0,176);
}
