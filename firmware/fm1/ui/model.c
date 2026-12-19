// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Host fixture model. Never serialise this structure as a device or APVTS patch.
#include "navigation.h"
enum Param {
    OFF,CUT,RES,FENV,TM1,SH1,RNG1,OP,SH2,TM2,RNG2,DET,BAL,SUB,NOISE,SUBSH,FLFO,
    GAIN,TRACK,GLIDE,LEG,SLOT,SRC,DST,AMT,A1,D1,S1,R1,A2,D2,S2,R2,
    W1,RATE1,FADE1,TR1,W2,RATE2,FADE2,TR2,SYNC1,DIV1,SYNC2,DIV2,
    DIR,OCT,PAT,DIV,NOTE,EVENT,VEL,LANE,TEMPO,LENGTH,GROOVE,GATE,ROT,GRID,
    MIDI,CLK,TUNE,MODE,COUNT
};
typedef struct { const char *label,*name; int lo,hi,init; } ParamSpec;
static const ParamSpec specs[COUNT]={
    {"","",0,0,0},{"CUT","Cutoff Hz",10,20000,8000},{"RES","Resonance %",0,100,15},
    {"ENV","Envelope depth",0,63,32},{"TMBR","OSC 1 timbre",0,127,0},
    {"SHAPE","OSC 1 model",0,34,1},{"RANGE","Semitones",-48,48,0},{"OPER","Mix operator",0,13,0},
    {"SHAPE","OSC 2 model",0,34,1},{"TMBR","OSC 2 timbre",0,127,16},{"RANGE","Semitones",-48,48,-12},
    {"DET","Detune",0,127,12},{"BAL","Balance",0,127,32},{"SUB","Sub level",0,127,0},
    {"NOISE","Noise level",0,127,0},{"TYPE","Sub model",0,10,0},{"LFO","LFO depth",0,63,0},
    {"dB","Mixer out dB",-180,0,0},{"KEY","Key trim %",0,100,50},{"GLIDE","Portamento",0,127,0},
    {"LEG","Legato",0,1,0},{"SLOT","Route",1,12,9},{"FROM","Source",0,31,20},
    {"TO","Destination",0,26,1},{"AMT","Depth",-63,63,63},
#define ADSR(d,s,r) {"ATK","Attack",0,127,0},{"DEC","Decay",0,127,d},{"SUS","Sustain",0,127,s},{"REL","Release",0,127,r}
    ADSR(50,20,60),ADSR(40,90,30),
#define MOD(rate) {"WAVE","Waveform",0,20,1},{"RATE","Free rate",0,127,rate},{"FADE","Attack",0,127,0},{"TRIG","Retrigger",0,3,0}
    MOD(80),MOD(3),
#define CLOCK_PAIR {"SYNC","Timing",0,1,0},{"BEAT","Division",0,7,3}
    CLOCK_PAIR,CLOCK_PAIR,
    {"DIR","Direction",0,4,0},{"OCT","Octaves",1,4,1},{"PTN","Pattern",0,15,1},{"DIV","Division",0,11,7},
    {"NOTE","Note",0,127,60},{"TYPE","Step event",0,2,0},{"VEL","Velocity",0,7,6},{"CTRL","Controller",0,15,0},
    {"BPM","Tempo",40,240,120},{"LEN","Active steps",1,16,16},{"GRV","Groove",0,127,0},
    {"GATE","Gate %",5,100,50},{"ROT","Rotation",0,15,0},{"GRID","Groove template",0,5,0},
    {"CHAN","MIDI channel",0,16,0},{"CLOCK","Clock",0,1,0},{"TUNE","Input tune",0,2,0},
    {"TRIG","Play mode",0,2,0}
};
typedef struct {const char *name; int k[4];} PageSpec;
static const PageSpec pages[PAGES]={
    {"HOME",{CUT,RES,FENV,TM1}},{"OSC 1",{SH1,TM1,RNG1,OP}},{"OSC 2",{SH2,TM2,RNG2,DET}},
    {"MIX",{BAL,SUB,NOISE,SUBSH}},{"FILTER",{CUT,RES,FENV,FLFO}},{"VOICE",{GAIN,TRACK,GLIDE,LEG}},
    {"MATRIX",{SLOT,SRC,DST,AMT}},{"ENV 1",{A1,D1,S1,R1}},{"ENV 2",{A2,D2,S2,R2}},
    {"LFO 1",{W1,RATE1,FADE1,TR1}},{"LFO 2",{W2,RATE2,FADE2,TR2}},{"TIMING",{SYNC1,DIV1,SYNC2,DIV2}},
    {"ARP",{DIR,OCT,PAT,DIV}},{"STEPS",{NOTE,EVENT,VEL,LANE}},{"CLOCK",{TEMPO,LENGTH,DIV,GROOVE}},
    {"PLAY",{MODE,GATE,ROT,GRID}},{"MIDI",{MIDI,CLK,TUNE,0}},{"PANIC",{0}},
    {"LOAD",{0}},{"SAVE",{0}},{"DISCARD",{0}},{"FX",{0}}
};
typedef struct {int p[COUNT], route[12][3];} Patch;
typedef struct {int data[16][4], step,head,run,rec,arp,dirty;
    int transpose,note,articulation;} Pattern;
typedef struct {
    Nav nav;
    Patch sound,bank[6];
    Pattern seq;
    int style,slot,browse,save,dirty,oct,held[27],order[27],serial,stepMode,edited,timer,master,saved,extHeld;
} Panel;
static Panel m;
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
static int *param(int id){
    if(id>=NOTE && id<=LANE) return &m.seq.data[m.seq.step][id-NOTE];
    if(id>=SRC && id<=AMT) return &m.sound.route[m.sound.p[SLOT]-1][id-SRC];
    return &m.sound.p[id];
}
int get(int id){return id>=0 && id<COUNT ? *param(id):0;}
int page(void){return m.nav.page;}
int assignment(int k){
    if(k<0 || k>3) return OFF;
    int id=pages[page()].k[k];
    if(id==RATE1 && get(SYNC1)) return DIV1;
    if(id==RATE2 && get(SYNC2)) return DIV2;
    return id;
}
void reset(int style){
    m=(Panel){0};
    m.style=!!style;
    m.master=40; m.save=3;
    int routes[12][3]={{0,4,0},{19,5,0},{19,2,0},{0,3,0},{1,8,0},{2,8,0},
        {21,2,0},{21,3,0},{20,1,63},{21,1,16},{8,6,32},{0,6,16}};
    for(int i=0;i<COUNT;i++) m.sound.p[i]=specs[i].init;
    for(int i=0;i<12;i++) for(int j=0;j<3;j++) m.sound.route[i][j]=routes[i][j];
    for(int i=0;i<6;i++) m.bank[i]=m.sound;
    m.bank[1].p[CUT]=980; m.bank[1].p[SUB]=64; m.bank[1].p[FENV]=45;
    m.bank[2].p[SH1]=10; m.bank[2].p[TM1]=66;
    for(int i=0;i<16;i++){
        int *s=m.seq.data[i]; s[0]=48+(int[]){0,7,12,3}[i%4];
        s[1]=i%5==2?1:i%5==1?2:0; s[2]=6; s[3]=(i*5)%16;
    }
}
void theme(int style){m.style=!!style;}
static void visit(int p){
    m.nav.page=p; m.stepMode=m.seq.rec=m.edited=m.timer=m.saved=0;
}
static void recall(void){
    // Separate pattern, global settings and cursor survive a patch load.
    int *p=m.sound.p;
    for(int i=1;i<=DIV2;i++) if(i!=SLOT) p[i]=m.bank[m.browse].p[i];
    for(int i=0;i<12;i++) for(int j=0;j<3;j++) m.sound.route[i][j]=m.bank[m.browse].route[i][j];
    m.slot=m.browse; m.dirty=0; visit(HOME);
}
static int held(void){
    int last=0,note=0;
    for(int i=0;i<27;i++)if(m.held[i]>0 && m.order[i]>last){last=m.order[i];note=m.held[i];}
    return note;
}
int position(void){return (m.seq.head+get(ROT))&15;}
static void land(void){
    int *s=m.seq.data[position()];
    if(!m.seq.run || s[1]==1){m.seq.note=-1;m.seq.articulation=0;return;}
    if(get(MODE) && held())m.seq.transpose=held()-60;
    int n=s[0]+(get(MODE)?m.seq.transpose:0);
    while(n<0)n+=12;
    while(n>127)n-=12;
    m.seq.articulation=s[1]!=2 || m.seq.note<0 ? 1 : m.seq.note==n?2:3;
    m.seq.note=n;
}
int generated(void){return m.seq.run?m.seq.note:-1;}
int articulation(void){return m.seq.articulation;}
static void play(int on){
    m.seq.run=!!on;m.seq.head=0;m.seq.note=-1;
    if(!on){m.seq.rec=0;m.seq.transpose=0;}
    land();
}
void button(int b){
    int p=page();
    if(b==B_FX){visit(FX);return;}
    if(b>=0 && b<=B_GLO){visit(navigate(&m.nav,b));return;}
    if(b==B_PLAY){play(!m.seq.run);return;}
    if(b==B_REC){
        if(p!=STEPS && p!=CLOCK && p!=PLAYMODE) {visit(STEPS);return;}
        if(p==PLAYMODE){visit(STEPS);return;}
        m.stepMode=0; m.seq.rec=m.seq.rec?0:p==CLOCK?2:1;return;
    }
    if(b==B_SAVE && p!=SAVE){visit(SAVE);return;}
    if(b==B_DOWN || b==B_UP){m.oct=clamp(m.oct+(b==B_UP?1:-1),-2,2);return;}
    if(b!=B_SEL && b!=B_SAVE) return;
    if(p==LOAD && m.dirty)visit(DISCARD);
    else if(p==LOAD || p==DISCARD) recall();
    else if(p==SAVE){m.bank[m.save]=m.sound; m.slot=m.browse=m.save;m.dirty=0;visit(HOME);m.saved=1;m.timer=800;}
    else if(p==STEPS && !m.seq.rec) m.stepMode^=1;
    else if(p==ARP) m.seq.arp^=1;
    else if(p==PANIC){for(int i=0;i<27;i++)if(m.held[i])m.held[i]=-1;m.extHeld=0;play(0);visit(HOME);}
}
static void detent(int enc,int d){
    int p=page();
    if(enc==1){
        if(p==SAVE || p==DISCARD) return;
        if(p!=LOAD)visit(LOAD);
        m.browse=(m.browse+d+6)%6;return;
    }
    if(enc==2){int next=turn_page(&m.nav,d);if(next!=p)visit(next);return;}
    if(enc==0){
        if(p==STEPS){m.seq.step=(m.seq.step+d+16)%16;return;}
        if(p==SAVE){m.save=3+(m.save-3+d+3)%3;return;}
        if(p==LOAD){m.browse=(m.browse+d+6)%6;return;}
        if(p!=HOME && p!=MATRIX)return;
    }
    int id=enc==0?(p==HOME?TEMPO:SLOT):assignment(enc-3);
    if(id==OFF || (id==TEMPO && get(CLK)))return;
    int *v=param(id), old=*v;
    int stride=id==CUT?(old+23)/24:1;
    *v=clamp(old+d*stride,specs[id].lo,specs[id].hi);
    if(id==SLOT || old==*v)return;
    if(id<=DIV2)m.dirty=1;
    if(id>=DIR && id<MIDI)m.seq.dirty=1;
    if(id==LENGTH)m.seq.head%=*v;
    m.edited=id;m.timer=750;m.saved=0;
}
void wheel(int enc,int n){
    if(enc<0 || enc>6 || n>512 || n< -512)return;
    while(n){int d=n<0?-1:1;detent(enc,d);n-=d;}
}
void key(int i,int down){
    if(i<0 || i>=27)return;
    if(!down){int was=m.held[i];m.held[i]=0;if(was>0 && get(MODE)==1 && !held() && !get(CLK))play(0);return;}
    if(m.held[i])return;
    if(m.stepMode){
        static const int white[]={0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
        for(int j=0;j<16;j++)if(white[j]==i)m.seq.step=j;
        m.held[i]=-1;return;
    }
    m.held[i]=53+12*m.oct+i;m.order[i]=++m.serial;
    if(get(MODE) && !get(CLK) && !m.seq.run)play(1);
    if(m.seq.rec==1 || (m.seq.rec==2 && m.seq.run)){
        int j=m.seq.rec==1?m.seq.step:position();
        m.seq.data[j][0]=m.held[i];m.seq.data[j][1]=0;m.seq.dirty=1;
        if(m.seq.rec==1)m.seq.step=(j+1)%16;
    }
}
void midi(int cmd){if(cmd==123)m.extHeld=0;if(cmd==144)m.extHeld=1;if(get(CLK)&&(cmd==250||cmd==252))play(cmd==250);}
void master(int x){m.master=clamp(x,0,100);}
void tick(int ms){if(ms>0 && m.timer>0){m.timer-=ms;if(m.timer<=0)m.edited=m.saved=0;}}
void advance(void){if(m.seq.run){m.seq.head=(m.seq.head+1)%get(LENGTH);land();}}
int interval(void){static const int ticks[]={192,96,64,48,32,24,16,12,8,6,4,3};return 1250*ticks[get(DIV)]/get(TEMPO);}

int external(void){return get(CLK);}
int running(void){return m.seq.run;}
