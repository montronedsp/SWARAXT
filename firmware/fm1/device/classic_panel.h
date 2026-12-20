/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
static int board_page(unsigned p){
#ifdef SWARA_F07
    return p==FILTER || p==HOME;
#else
    return p==FILTER || (p==HOME && filter_patch.on);
#endif
}
static void filter_select(int select){
    if(select){
        if(!quiet() || fm1_in.notes || any_midi() || midi_sustain
#ifdef SWARA_F05
           || clk_run || clk_req
#endif
        )status=9;
        else {filter_patch.on=select>0;status=0;}
    }
}
static void board_edit(unsigned p,int select,int *d){
#ifdef SWARA_F12
    (void)select;
#else
    if(p==FILTER)filter_select(select);
#endif
    if(!board_page(p))return;
    unsigned cut=vary(filter_patch.cut,d[0],254);
#ifdef SWARA_F06
    if(filter_patch.cut!=cut)pair.motion.tone.fine=0;
#endif
    filter_patch.cut=cut;
    filter_patch.res=vary(filter_patch.res,d[1],63);
    d[0]=d[1]=0;
}
static void board_strip(unsigned p,const char **labels,const char **v,char buf[4][6]){
    unsigned t=panel_tenths[filter_patch.cut];
#ifdef SWARA_F06
    // Interpolate the displayed knob value using the existing panel LUT.
    // The circuit itself uses the Q8 target, never these rounded tenths.
    int fine=pair.motion.tone.fine;
    if(fine>0 && filter_patch.cut<254)t+=((panel_tenths[filter_patch.cut+1]-t)*fine+128)/256;
    if(fine<0 && filter_patch.cut)t-=((t-panel_tenths[filter_patch.cut-1])*(-fine)+128)/256;
#endif
    char *s=buf[0];
    if(t<1000){
        s=number(s,t/10);*s++='.';*s++='0'+t%10;*s=0;
    }else{
        unsigned hz=(t+5)/10;
        if(hz>=10000)*s++='0'+hz/10000;
        if(hz>=1000)*s++='0'+(hz/1000)%10;
        if(hz>=1000 && hz%1000<100)*s++='0';
        if(hz>=1000 && hz%1000<10)*s++='0';
        number(s,hz%1000);
    }
    number(buf[1],filter_patch.res);
    labels[0]="HZ";labels[1]="RES";v[0]=buf[0];v[1]=buf[1];
    if(p==FILTER)for(int i=2;i<4;i++){labels[i]="--";v[i]="--";}
}
static void board_title(void){
    char muted[14]="Muted N";
    if(trip_note)number(muted+7,trip_note);
    const char *title=filter_trip?(trip_note?muted:"Idle mute"):
        !filter_patch.on?"Dry":first_note?"Classic":"Ready";
    center(0,0,240,&FONT_L,title,AMBER);
    unsigned share=trip_share;
    if(filter_trip && share<=100){
        char detail[24]="FIR ";
        char *end=number(detail+4,share);
        memcpy(end,"%  Core ",8);
        end=number(end+8,100-share);
        *end++='%';*end=0;
        center(0,36,240,&FONT_S,detail,C_WHITE);
    }else center(0,36,240,&FONT_S,
#ifdef SWARA_F12
        "GLO K1  Dry / Classic"
#else
        "SELECT  Dry / Classic"
#endif
        ,C_WHITE);
}
static void board_help(void){
    unsigned n=filter_patch.cut*220u/254u;
    cv_rect(10,4,220,4,TILE);
    if(n)cv_rect(10,4,n,4,AMBER);
    unsigned trip=filter_trip;
    char limit_hint[24]="Limit ";
    if(trip){
        char *end=number(limit_hint+6,trip-1);
#ifdef SWARA_F12
        memcpy(end,"/256  GLO Dry",sizeof "/256  GLO Dry");
#else
        memcpy(end,"/256  < Dry",sizeof "/256  < Dry");
#endif
    }
    const char *hint=trip?limit_hint:status==9?"Release first":
#ifdef SWARA_F12
                     filter_patch.on?"IR3109 / Eco 2x":"Dry path";
#else
                     filter_patch.on?"IR3109 / Eco 2x":"F02 / turn right";
#endif
    center(0,22,240,&FONT_S,hint,C_WHITE);
}
