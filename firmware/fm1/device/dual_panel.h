/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * The approved four-knob Amber pages. The public values are not quantized
 * until the mixer receives its snapshot. The user wavetable is the ROM seed. */
static const char *const waves[]={
    "Off","Analog Saw","Analog Square","Analog Triangle","CZ Saw","CZ Resonant",
    "CZ Triangle","CZ Pulse","CZ Sync","Quad Saw Pad","Linear FM",
    "Wavetable 1","Wavetable 2","Wavetable 3","Wavetable 4","Wavetable 5","Wavetable 6",
    "Wavetable 7","Wavetable 8","User Wave / ROM","8-bit Land","Crushed Sine","Dirty PWM",
    "Filtered Noise","Vowel","Wavetable 9","Wavetable 10","Wavetable 11","Wavetable 12",
    "Wavetable 13","Wavetable 14","Wavetable 15","Wavetable 16","Wavetable 17","Wavetable 18"};
static const char *const short_wave[]={
    "Off","Saw","Square","Tri","CZ Saw","CZ Res","CZ Tri","CZ Pls","CZ Syn","Quad","FM",
    "WT 1","WT 2","WT 3","WT 4","WT 5","WT 6","WT 7","WT 8","User","8-Bit","Crush","Dirty",
    "Noise","Vowel","WT 9","WT 10","WT 11","WT 12","WT 13","WT 14","WT 15","WT 16","WT 17","WT 18"};
static const char *const operators[]={
    "Sum","Sync","Ring","XOR","Fuzz","Crsh4","Crsh8","Fold","Bits","Duo","PP 2","PP 4","PP 8","SEQ"};
static const char *const op_title[]={
    "Sum","Hard Sync","Ring Mod","XOR","Fuzz","Crush 4","Crush 8","Fold","Bit Mask",
    "Duo","Ping Pong 2","Ping Pong 4","Ping Pong 8","Source Mask"};
static const char *const subs[]={"Sq -1","Tri -1","Pls -1","Sq -2","Tri -2","Pls -2",
                                "Click","Glitch","Blow","Metal","Pop"};
static const char *const ratios[]={"0.125","0.25","0.5","0.504","0.707","0.785","1","1.004",
    "1.414","1.57","1.75","2","2.008","2.25","2.75","2.828","3","3.141","3.461","4","4.242",
    "4.711","5","5.656","8"};

static int dual_page(int p){return p==OSC1 || p==OSC2 || p==MIX || p==VOICE;}
static uint8_t vary(uint8_t v,int d,int hi){return (uint8_t)limit((int)v+d,0,hi);}
static void dual_edit(int p,int select,const int *d){
    SwControls *c=&mono.patch;
    if(p==OSC1 || p==OSC2){
        int i=p==OSC2;
        uint8_t *t=i?&pair.second:&c->timbre;
        int8_t *r=i?&pair.range2:&c->range;
        pair.shape[i]=vary(pair.shape[i],d[0],34);
        *t=vary(*t,d[1],127);
        // Preserve the stored range on shape changes. In FM each turn
        // steps from the displayed ratio, even after a four-octave offset.
        if(d[2]){
            int span=pair.shape[i]==10?12:48;
            *r=(int8_t)limit(limit(*r,-span,span)+d[2],-span,span);
        }
        if(i)pair.detune=vary(pair.detune,d[3],127);
#ifdef SWARA_F12
        else pair.balance=vary(pair.balance,d[3],127);
#else
        else pair.op=vary(pair.op,d[3],13);
#endif
        pair.balance=vary(pair.balance,select,127);
    }else if(p==MIX){
#ifdef SWARA_F12
        pair.op=vary(pair.op,d[0],13);
        pair.balance=vary(pair.balance,d[1],127);
        pair.sub=vary(pair.sub,d[2],127);
        pair.noise=vary(pair.noise,d[3],127);
        pair.trim=vary(pair.trim,-select,180);
#else
        pair.balance=vary(pair.balance,d[0],127);
        pair.sub=vary(pair.sub,d[1],127);
        pair.noise=vary(pair.noise,d[2],127);
        pair.subshape=vary(pair.subshape,d[3],10);
        if(pair.op==13)pair.mask=vary(pair.mask,select,15);
        else pair.trim=vary(pair.trim,-select,180);
#endif
    }else if(p==VOICE){
#ifdef SWARA_F12
        pair.subshape=vary(pair.subshape,d[2],10);
        pair.mask=vary(pair.mask,d[3],15);
#endif
        pair.trim=vary(pair.trim,-d[0],180);
#ifdef SWARA_F06
        pair.motion.tone.track=limit(pair.motion.tone.track+d[1],-50,50);
#endif
    }
}
static char *trim_text(char *dst){
    char *p=dst;
    if(pair.trim)*p++='-';
    p=number(p,pair.trim/10);*p++='.';*p++=(char)('0'+pair.trim%10);*p=0;
    return dst;
}
static void dual_strip(int page,const char **labels,const char **values,char buf[4][6]){
    if(page==OSC1 || page==OSC2){
        int i=page==OSC2;
        unsigned wave=pair.shape[i];
        int range=i?pair.range2:mono.patch.range;
        labels[0]="SHAPE";labels[1]="TMB";labels[2]=wave==10?"RATIO":"SEMI";labels[3]=i?"FINE":"OP";
        values[0]=short_wave[wave];
        number(buf[1],i?pair.second:mono.patch.timbre);values[1]=buf[1];
        if(wave==10)values[2]=ratios[limit(range+12,0,24)];
        else{
            buf[2][0]=range<0?'-':'+';
            number(buf[2]+1,range<0?-range:range);
            values[2]=buf[2];
        }
#ifdef SWARA_F12
        labels[3]=i?"FINE":"BAL";
        number(buf[3],i?pair.detune:pair.balance);values[3]=buf[3];
#else
        number(buf[3],pair.detune);
        values[3]=i?buf[3]:operators[pair.op];
#endif
    }else if(page==MIX){
#ifdef SWARA_F12
        labels[0]="OP";labels[1]="BAL";labels[2]="SUB";labels[3]="NOISE";
        values[0]=operators[pair.op];
        number(buf[1],pair.balance);number(buf[2],pair.sub);number(buf[3],pair.noise);
        for(unsigned j=1;j<4;j++)values[j]=buf[j];
#else
        labels[0]="BAL";labels[1]="SUB";labels[2]="NOISE";labels[3]="SHAPE";
        number(buf[0],pair.balance);number(buf[1],pair.sub);number(buf[2],pair.noise);
        values[0]=buf[0];values[1]=buf[1];values[2]=buf[2];values[3]=subs[pair.subshape];
#endif
    }else{
        labels[0]="dB";values[0]=trim_text(buf[0]);
        for(int j=1;j<4;j++){labels[j]="--";values[j]="--";}
#ifdef SWARA_F06
#ifdef SWARA_F12
        labels[2]="SHAPE";values[2]=subs[pair.subshape];
        labels[3]="MASK";number(buf[3],pair.mask);values[3]=buf[3];
#endif
        labels[1]="KEY%";number(buf[1],50+pair.motion.tone.track);values[1]=buf[1];
#endif
    }
}
static void dual_title(int page){
    int osc=page==OSC1 || page==OSC2;
    const char *name=osc?waves[pair.shape[page==OSC2]]:page==MIX?op_title[pair.op]:"Post Mixer";
    int big=text_w(&FONT_L,name)<=232;
    center(0,big?0:8,240,big?&FONT_L:&FONT_S,name,AMBER);
    char text[8];
#ifdef SWARA_F12
    int seq=page==VOICE && pair.op==13;
#else
    int seq=page==MIX && pair.op==13;
#endif
    if(osc)number(text,pair.balance);
    else if(seq)number(text,pair.mask);
    else trim_text(text);
    cv_text(10,36,&FONT_S,osc?"SELECT Balance":seq?(page==VOICE?"K4  Mask":"SELECT Mask"):page==VOICE?"K1  Trim dB":"SELECT Trim dB",C_WHITE);
    cv_text(230-text_w(&FONT_S,text),36,&FONT_S,text,AMBER);
}
static void dual_help(int page){
    int osc=page==OSC1 || page==OSC2;
#ifdef SWARA_F12
    int mask=page==VOICE && pair.op==13;
#else
    int mask=page==MIX && pair.op==13;
#endif
    unsigned width=osc?pair.balance*220u/127u:(180u-pair.trim)*220u/180u;
    if(mask){
        const char *const source[]={"O1","O2","SUB","NOI"};
        for(unsigned j=0;j<4;j++)center(10+j*55,0,55,&FONT_S,source[j],pair.mask&(j==0?2:j==1?1:1u<<j)?AMBER:TILE);
    }else{
        cv_rect(10,4,220,4,TILE);
        if(width)cv_rect(10,4,width,4,AMBER);
        if(osc)cv_rect(119,1,2,10,C_WHITE);
    }
#ifdef SWARA_F05
#ifdef SWARA_F12
    center(0,22,240,&FONT_S,osc?"ALG Page   PRE Sound":page==MIX?"SEL  Shape / Mask":"SEL  Mixer",C_WHITE);
#else
    center(0,22,240,&FONT_S,"ALG Page   PRE Sound",C_WHITE);
#endif
#else
    center(0,22,240,&FONT_S,"ALG Page   PRE Click",C_WHITE);
#endif
}
