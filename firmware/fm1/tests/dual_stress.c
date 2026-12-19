// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// Compile the actual board application under its host HAL. No device I/O.
#define main fm_host_main
#include "swara.c"
#undef main
#include <assert.h>
#include <math.h>
#include <time.h>

static int32_t pcm[512];
static void pump(void){
    publish();
    memset(pcm,0,sizeof pcm);
    app_audio(pcm,256);
}
static void compare_dry(void){
    SwControls c=SW_DEFAULTS;
    SwVoice old=SW_INIT, newer=SW_INIT;
    DualPatch p=DUAL_INIT;
    DualAudio a=DUAL_AUDIO_INIT;
    int bends[]={-320,-127,0,127,320};
    unsigned samples=0;
    dual_reset();
    for(int note=1;note<=127;note++)for(int range=-24;range<=24;range++)for(int b=0;b<5;b++){
        c.note=note;c.range=range;c.strike++;c.gate=1;
        c.timbre=(note+range*7+256+b*5)&127;
        c.velocity=127-(note%127);
        for(int i=0;i<180;i++){
            if(i==130)c.gate=0;
            int x=sw_frame(&old,&c,bends[b]);
            int y=dual_frame(&newer,&c,&p,bends[b],&a);
            if(x!=y){
                fprintf(stderr,"F01-D mismatch n=%d range=%d bend=%d sample=%d: %d / %d\n",
                        note,range,bends[b],i,x,y);abort();
            }
            samples++;
        }
    }
    fprintf(stderr,"F01-D dry differential PASS %u output frames, notes 1..127, ranges -24..24, five bends\n",samples);
}

static void trim_law(void){
    double worst=0;
    for(int from=0;from<=180;from++)for(int to=0;to<=180;to++){
        Trim g=UNITY_TRIM;
        for(int j=0;j<157;j++)trim_sample(&g,from,127);
        float start=powf(10.f,-from*0.1f/20.f),end=powf(10.f,-to*0.1f/20.f);
        float current=start,increment=(end-start)/157;
        for(int j=1;j<=157;j++){
            int y=trim_sample(&g,to,-128);
            assert(y>=-8192 && y<0);
            current=j==157?end:current+increment;
            double error=fabs(20*log10((g.now/131072.)/current));
            if(error>worst)worst=error;
        }
        assert(!g.left && g.now==sw_trim_q17[to]);
    }
    assert(worst<.001);
    fprintf(stderr,"Trim PASS 32761 ramps, worst coefficient error %.7f dB\n",worst);
}

static void labels(int p){
    const char *l[4],*v[4];char buf[4][6];
    dual_strip(p,l,v,buf);
    for(int k=0;k<4;k++){
        assert(text_w(&FONT_S,l[k])<=58 && text_w(&FONT_S,v[k])<=58);
    }
}
static void panel(void){
    controls(1u<<BTN_EDIT);assert(nav.page==OSC1);
    host_enc[ENC_KNOB3]=48;controls(0);
    host_enc[ENC_KNOB1]=9;controls(0);assert(mono.patch.range==48);
    host_enc[ENC_KNOB3]=-1;controls(0);assert(mono.patch.range==11);
    for(int j=0;j<2;j++){
        page_to(j?OSC2:OSC1);
        for(int w=0;w<35;w++){
            host_enc[ENC_KNOB1]=w-(int)pair.shape[j];
            host_enc[ENC_KNOB2]=127;host_enc[ENC_KNOB4]=127;
            controls(0);assert(pair.shape[j]==w);
            assert(text_w(&FONT_S,waves[w])<=232);
            labels(nav.page);
            if(w==10)for(int ratio=-12;ratio<=12;ratio++){
                host_enc[ENC_KNOB3]=ratio==-12?-48:1;controls(0);
                assert((j?pair.range2:mono.patch.range)==ratio);
                labels(nav.page);
            }
        }
        if(!j)assert(pair.shape[1]==1 && pair.second==16 && pair.range2==-12 && pair.detune==12);
    }
    assert(pair.detune==127 && pair.op==13 && pair.second==127 && mono.patch.timbre==127);
    page_to(MIX);
    host_enc[ENC_SELECT]=-15;controls(0);assert(!pair.mask && !pair.trim);
    for(int i=0;i<11;i++){
        host_enc[ENC_KNOB1]=127;host_enc[ENC_KNOB2]=127;host_enc[ENC_KNOB3]=127;
        host_enc[ENC_KNOB4]=i?1:0;controls(0);assert(pair.subshape==i);labels(MIX);
    }
    assert(pair.balance==127 && pair.sub==127 && pair.noise==127);
    for(int i=0;i<14;i++){pair.op=i;labels(OSC1);assert(text_w(&FONT_S,op_title[i])<=232);}
    page_to(VOICE);host_enc[ENC_KNOB1]=-120;controls(0);host_enc[ENC_KNOB1]=-120;controls(0);
    labels(VOICE);assert(pair.trim==180 && !dirty);
    pair=(DualPatch)DUAL_INIT;mono.patch=(SwControls)SW_DEFAULTS;
    fprintf(stderr,"Panel PASS both lanes, detents, mask, volatile trim and label widths\n");
}
static void ownership(void){
    pair.op=9;
    for(int k=0;k<1024;k++){
        unsigned n=30+k%48;
        for(unsigned j=0;j<32;j++)incoming_note(1u<<j,n,111);
        play(79,98);play(87,87);pump();
        assert(mono.count==3 && slots[current].pair.bass==n && slots[current].patch.note==87);
        stop(87);pump();assert(mono.patch.note==79 && slots[current].pair.bass==n);
        for(unsigned j=0;j<31;j++)incoming_note(1u<<j,n,0);
        mk_pedal(1);incoming_note(1u<<31,n,0);pump();
        assert(slots[current].pair.bass==n);mk_pedal(0);pump();
        assert(!slots[current].pair.bass && mono.count==1 && mono.patch.note==79);
        clear_all();pump();
        for(int i=0;i<512;i++)assert(!pcm[i]);
        assert(quiet() && !any_midi());
    }
    fprintf(stderr,"Duo PASS 1024 ownership cycles, 32 owners, newest / oldest, pedal and panic\n");
}
static uint64_t ticks(void){
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static int cmp_ns(const void *a,const void *b){
    uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}
static void workload(int id){
    clear_all();pump();
    pair=(DualPatch)DUAL_INIT;mono.patch=(SwControls)SW_DEFAULTS;
    pair.balance=64;pair.second=97;mono.patch.timbre=62;
    if(id<35){pair.shape[0]=pair.shape[1]=id;}
    else if(id<49){
        pair.op=id-35;pair.shape[0]=24;pair.shape[1]=9;pair.noise=47;pair.sub=84;
    }else{
        pair.shape[0]=pair.shape[1]=0;pair.subshape=id-49;pair.sub=127;
    }
    play(45,100);play(57,127);
    enum {N=1024};
    uint64_t samples[N],sum=0;
    int peak=0;int64_t mean=0;uint64_t square=0;
    for(int i=0;i<N;i++){
        if(i>=352){
            mono.patch.timbre=(i*17)&127;pair.second=127-mono.patch.timbre;
            pair.balance=i&127;pair.mask=i&15;
            pair.range2=i%97-48;mono.patch.range=(i*19)%97-48;
            midi_mod=127;midi_bend=i&1?8191:-8192;
            if(!(i%16)){play(1+(i*29)%127,127);click_on=1;app_tick(0,0);}
            if(!(i%83))pair.trim=(i*3)%181;
        }
        publish();memset(pcm,0,sizeof pcm);
        uint64_t start=ticks();
        app_audio(pcm,256);
        samples[i]=ticks()-start;sum+=samples[i];
        for(int j=0;j<512;j+=2){
            int x=pcm[j];
            assert(x==pcm[j+1] && x>-29491 && x<29491);
            if(abs(x)>peak)peak=abs(x);
            if(i>=176 && i<352)mean+=x;
            if(i<352)square+=(int64_t)x*x;
        }
        assert(voice.dc>=-8388608 && voice.dc<=8388608);
    }
    midi_mod=0;mk_bend_sm=0;midi_bend=0;click_on=0;
    double dc=(double)mean/(176*256*32768.);
    assert(fabs(dc)<.01 && square);
    qsort(samples,N,sizeof *samples,cmp_ns);
    printf("%d,%d,%.8f,%.8f,%.2f,%llu,%llu,%llu\n",id,peak,dc,sqrt(square/(double)(352*256))/32768.,
           (double)sum/N,(unsigned long long)samples[N/2],(unsigned long long)samples[1013],(unsigned long long)samples[N-1]);
}
int main(void){
    compare_dry();trim_law();panel();ownership();
    puts("case,peak_pcm,settled_dc_fs,rms_fs,host_mean_ns,host_median_ns,host_p99_ns,host_max_ns");
    for(int i=0;i<60;i++)workload(i);
    fprintf(stderr,"PASS 60 host workloads, 61440 x 256 frames, no synthesis clipping or settled DC failure\n");
}
