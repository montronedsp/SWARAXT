// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "model.c"
#include "glyphs.h"
#ifdef __wasm__
void *memset(void *p,int c,__SIZE_TYPE__ n){unsigned char *d=p;while(n--)*d++=c;return p;}
void *memcpy(void *p,const void *q,__SIZE_TYPE__ n){unsigned char *d=p;const unsigned char *s=q;while(n--)*d++=*s++;return p;}
#endif
typedef unsigned short Color;
static Color strip[16*240],bg,fg,low,accent,well;
static int y0;
static void box(int x,int y,int w,int h,Color c){
    int l=clamp(x,0,240),r=clamp(x+w,0,240);
    for(int j=clamp(y-y0,0,16); j<clamp(y+h-y0,0,16);j++)
        for(int i=l;i<r;i++)strip[j*240+i]=c;
}
static char buf[16][16];
static unsigned index_;
static char *num(int n,int sign,int digits){
    char *s=buf[index_++&15]+15;*s=0;
    int x=n<0?-n:n;
    do{*--s='0'+x%10;x/=10;}while(--digits>0 || x);
    if(n<0)*--s='-';else if(n && sign)*--s='+';
    return s;
}
static char *join(const char *a,const char *b){
    char *s=buf[index_++&15];int i=0;
    while(*a && i<15)s[i++]=*a++;
    while(*b && i<15)s[i++]=*b++;
    s[i]=0;return s;
}
static const char *pitch(int v){
    return join((const char*[]){"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}[v%12],num(v/12-1,0,1));
}
static int width(const char *s,int f){
    int n=0;while(*s)n+=glyph_width[f][*s++-32];return n;
}
static int overflow;
int overflows(void){return overflow;}
static void label(int x,int y,int w,int font,const char *s,Color color,int align){
    while(font>0 && width(s,font)>w)font--;
    int span=width(s,font);
    if(span>w) overflow++;
    x+=align==0?(w-span)/2:align>0?w-span:0;
    while(*s){
        int k=*s++-32;
        int n=glyph_width[font][k];
        for(int j=clamp(y0-y,0,30);j<clamp(y0+16-y,0,30);j++){
            unsigned bits=glyph_row[(font*95+k)*30+j];
            for(int i=0;i<n;i++)if((bits>>i)&1 && (unsigned)(x+i)<240)strip[(y+j-y0)*240+x+i]=color;
        }
        x+=n;
    }
}
#define mid(y,f,t,c) label(5,y,230,f,t,c,0)
#define left(y,f,t,c) label(10,y,220,f,t,c,-1)
static const char *presets[]={"Init Mono","Bass Study","Glass Reed","User 01","User 02","User 03"};
static const char *wave[]={"Off","Saw","Square","Triangle","CZ saw","CZ reso","CZ tri","CZ pulse","CZ sync","Quad","FM","WT1","WT2","WT3","WT4","WT5","WT6","WT7","WT8","User","8-bit","Crush","Dirty","Noise","Vowel","WT9","WT10","WT11","WT12","WT13","WT14","WT15","WT16","WT17","WT18"};
static const char *src[]={"LFO1","LFO2","Seq","Seq1","Seq2","Step","Wheel","Aft","Bend","Bias","CV1","CV2","CV3","CV4","CC A","CC B","CC C","CC D","Noise","ENV1","ENV2","Vel","Rand","Note","Gate","Audio","Op1","Op2","4","8","16","32"};
static const char *dst[]={"Cut","VCA","PWM1","PWM2","Osc1","Osc2","Pitch","Fine","Bal","Noise","Sub","Res","CV1","CV2","Atk","LFO1","LFO2","Trig1","Trig2","A1","D1","S1","R1","A2","D2","S2","R2"};
#define CHOICE(...) ((const char*[]){__VA_ARGS__}[v])
static const char *value(int id,int full){
    int v=get(id);
    switch(id){
    case OFF:return "-";
    case CUT:if(!full && v>=1000)return join(join(num(v/1000,0,1),"k"),num(v/100%10,0,1));break;
    case TRACK:case RES:case GATE:return join(num(v,0,1),"%");
    case GAIN:{int a=-v;return join(join(v<0 && v>-10?"-0":num(v/10,0,1),"."),num(a%10,0,1));}
    case SH1:case SH2:if(!full && v==3)return "Tri";if(!full && v==7)return "CZ P"; if(!full && v==8)return "CZ S";return wave[v];
    case LEG:return v?"On":"Off";
    case OP:return CHOICE("Sum","Sync","Ring","XOR","Fuzz","Cr 4","Cr 8","Fold","Bits","Duo","Ping2","Ping4","Ping8","P Seq");
    case SUBSH:return CHOICE("Sq -1","Tri -1","Pls -1","Sq -2","Tri -2","Pls -2","Click","Glitch","Blow","Metal","Pop");
    case SRC:return src[v];case DST:return dst[v];
    case W1:case W2:if(v>4)return join("W",num(v-4,0,1));return CHOICE("Tri","Square","S&H","Ramp","Step");
    case TR1:case TR2:return CHOICE("Free","Retrig","Env","Once");
    case SYNC1:case SYNC2:return v?"Sync":"Free";
    case DIV1:case DIV2:return CHOICE("1/32","1/16","1/8","1/4","1/2","1/1","2/1","4/1");
    case DIR:return CHOICE("Up","Down","U/D","Rand","Order");
    case DIV:return CHOICE("1/1","1/2","1/2T","1/4","1/4T","1/8","1/8T","1/16","1/16T","1/32","1/32T","1/64");
    case NOTE:return pitch(v);
    case EVENT:return CHOICE("Note","Rest","Tie");
    case VEL:return num(v*16,0,1);
    case MIDI:if(!v)return "Omni";break;
    case CLK:return v?"Ext":"Int";
    case TUNE:return CHOICE("Off","Tune","Quant");
    case MODE:return CHOICE("Free","Note","Jam");
    case TEMPO:if(get(CLK))return "Ext";break;
    default:break;
    }
    return num(v,specs[id].lo<0,1);
}
static void controls(void){
    if(!assignment(0)){
        const char *action=page()==SAVE?"SAVE / SEL   Store in RAM":page()==PANIC?"SEL   Release all notes":page()==LOAD?"SEL   Load selected":page()==DISCARD?"SEL   Discard edits":"FX reserved";
        mid(179,1,action,accent);mid(208,1,"HOME   Cancel",fg);return;
    }
    for(int i=0;i<4;i++){
        int id=assignment(i),x=i*60,edit=id && id==m.edited;
        box(x+1,166,58,74,edit?accent:well);
        if(!id)continue;
        label(x+2,171,56,0,specs[id].label,edit?bg:low,0);
        label(x+2,192,56,2,value(id,0),edit?bg:fg,0);
        label(x+2,219,56,0,join("K",num(i+1,0,1)),edit?bg:accent,0);
    }
}
static void body(int p){
    int f=family(p);
    if(p==STEPS){
        label(6,35,131,1,m.stepMode?"KEYS: STEPS":"KEYS: NOTES",m.stepMode?accent:fg,-1);
        label(138,35,96,0,m.seq.rec?"REC STEP":"SEL  Swap",m.seq.rec?0xfaeb:low,1);
        for(int i=0;i<16;i++){
            int x=5+i%4*58,y=56+i/4*26,s=i==m.seq.step,h=m.seq.run && position()==i;
            box(x,y,55,24,s?accent:well);
            if(h)box(x+2,y+2,5,20,s?bg:accent);
            label(x+8,y+3,23,1,num(i+1,0,2),s?bg:((i-get(ROT)+16)%16)>=get(LENGTH)?low:fg,0);
            label(x+32,y+4,21,0,((i-get(ROT)+16)%16)>=get(LENGTH)?"x":(const char*[]){"N","-","~"}[m.seq.data[i][1]],s?bg:low,0);
            box(x+8,y+21,m.seq.data[i][3]*3,2,s?bg:accent);
        }return;
    }
    if(m.edited || m.saved){
        mid(52,1,m.saved?"Stored in RAM":specs[m.edited].name,low);
        mid(84,3,m.saved?presets[m.slot]:value(m.edited,1),accent);
        mid(133,1,presets[m.slot],fg);return;
    }
    if(p==HOME){
        if(!m.style){
            left(45,1,m.slot<3?"FACTORY   /   UI STUDY":"USER   /   RAM",low);
            left(69,3,presets[m.slot],fg);
            box(10,110,220,1,well);
            label(10,124,70,2,held()?pitch(held()):"Idle",accent,-1);
            label(76,127,82,1,join("Oct ",num(m.oct,1,1)),fg,0);
            label(153,127,77,1,join("Step ",num(position()+1,0,2)),low,1);
        }else{
            mid(42,3,presets[m.slot],fg);
            mid(83,3,held()?pitch(held()):"Ready",accent);
            label(8,133,100,1,join("OCT ",num(m.oct,1,1)),fg,-1);
            label(112,133,120,1,join("STEP ",num(position()+1,0,2)),fg,1);
        }
        return;
    }
    if(p==LOAD || p==SAVE){
        int n=p==SAVE?m.save:m.browse;
        left(39,1,p==SAVE?"Select user slot":"Preset preview / no load",low);
        for(int j=-1;j<=1;j++){
            int i=p==SAVE?3+(n-3+3+j)%3:(n+6+j)%6,y=96+32*j;
            if(!j)box(7,y-3,226,28,accent);
            label(14,y,46,1,num(i+1,0,2),j?low:bg,-1);
            label(53,y,178,2,presets[i],j?fg:bg,-1);
        }return;
    }
    if(p==DISCARD || p==PANIC || p==FX){
        mid(62,2,p==PANIC?"All notes off?":p==FX?"FX offline":"Discard edits?",fg);
        mid(107,1,p==DISCARD?presets[m.browse]:"UI study only",low);return;
    }
    label(10,38,172,1,presets[m.slot],low,-1);
    label(180,38,52,1,join(join(num(p-first[f]+1,0,1),"/"),num(count[f],0,1)),accent,1);
    if(p==MATRIX){
        for(int j=-1;j<=1;j++){
            int n=(get(SLOT)-1+12+j)%12,*r=m.sound.route[n],y=97+32*j;
            if(!j)box(7,y-4,226,29,accent);
            Color c=j?fg:bg;
            label(10,y,29,1,num(n+1,0,2),c,0);label(41,y,57,1,src[r[0]],c,0);
            label(98,y,17,1,">",c,0);label(114,y,62,1,dst[r[1]],c,0);
            label(176,y,49,1,num(r[2],1,1),c,1);
        }return;
    }
    if(p==ENV1 || p==ENV2){
        for(int i=0;i<4;i++){
            int x=i*60+13,h=get(assignment(i))*79/127;
            box(x,69,34,81,well);box(x,148-h,34,h+2,accent);
        }return;
    }
    const char *headline=p==OSC1?value(SH1,1):p==OSC2?value(SH2,1):p==FILTER?"Classic IR3109":p==MIX?value(OP,1):
        p==VOICE?"Mono voice":p==LFO1||p==LFO2?value(assignment(0),1):p==TIMING?"LFO 1  /  LFO 2":
        p==ARP?(m.seq.arp?"Arp on":"Arp off"):p==CLOCK?(get(CLK)?"External":"Internal"):p==PLAYMODE?value(MODE,1):"MIDI input";
    const char *detail=p==ARP?"SEL   Toggle":p==CLOCK?(m.seq.rec?"Live entry armed":"REC   Arm live"):
        p==PLAYMODE?"Transport fixture":p==GLOBAL?"Omni = all channels":p==FILTER?"Cutoff in Hz":
        p==LFO1 || p==LFO2?(get(p==LFO1?SYNC1:SYNC2)?"Beat division":"Free rate"):
        p==OSC1||p==OSC2?"Range in semitones":p==TIMING?"Sync + beat division":p==MIX?"Oscillator mix":"Post mixer trim";
    mid(78,3,headline,m.style?accent:fg);mid(126,1,detail,m.style?fg:accent);
}
Color *render(int y){
    y0=y;index_=0;overflow=0;
    bg=m.style?0x1081:0x0883; fg=0xf7de;low=m.style?0xc617:0xa5d8;
    accent=m.style?0xfe29:0x5f59;well=m.style?0x29a4:0x19a8;
    box(0,y,240,16,bg);
    Color h=m.style?bg:accent;
    box(0,0,240,30,m.style?accent:well);
    label(6,6,93,1,pages[page()].name,h,-1);
    if(m.dirty || m.seq.dirty)label(91,5,13,2,"*",h,0);
    label(105,7,67,0,get(CLK)?"EXT":join(num(get(TEMPO),0,1)," BPM"),m.style?bg:fg,0);
    label(172,6,62,1,m.seq.rec?"REC":m.seq.run?"PLAY":"STOP",m.seq.rec?0xf902:h,1);
    body(page());controls();return strip;
}
