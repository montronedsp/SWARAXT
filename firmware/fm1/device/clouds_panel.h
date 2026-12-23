/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
static int space_page;
static void space_edit(const int *d){
    space.mix=vary(space.mix,d[0],127);
    space.decay=vary(space.decay,d[1],127);
    space.damp=vary(space.damp,d[2],127);
    space.on=vary(space.on,d[3],1);
}
static void space_strip(const char **labels,const char **v,char buf[4][6]){
    labels[0]="MIX";labels[1]="DECAY";labels[2]="DAMP";labels[3]="REV";
    number(buf[0],space.mix);number(buf[1],space.decay);number(buf[2],space.damp);
    v[0]=buf[0];v[1]=buf[1];v[2]=buf[2];v[3]=cloud_trip?"Limit":space.on?"On":"Off";
}
static void space_fault(char line[24],unsigned trip,uint32_t ticks){
    memcpy(line,trip==WET_LATE?"Wet LAG ":trip==WET_WORK?"Wet CPU ":"Wet ISR ",8);
    format_peak(line,ticks);
}
static void space_title(void){
#ifdef SWARA_F12_RC
    center(0,8,240,&FONT_S,"Stereo reverb",AMBER);
#else
    center(0,0,240,&FONT_L,"Clouds",AMBER);
#endif
    unsigned trip=cloud_trip;
    if(trip){
        char line[24];
        space_fault(line,trip,cloud_trip_ticks);
        center(0,37,240,&FONT_S,line,C_WHITE);
        return;
    }
    center(0,37,240,&FONT_S,filter_trip?"LOAD LIMIT / FILTER":
           space.on?"Fine  /  44.1 kHz":"Fine  /  K4 On",C_WHITE);
}
static void space_help(void){
    center(0,12,240,&FONT_S,cloud_trip?"K4 Off to reset":"SELECT left / FX",C_WHITE);
}
