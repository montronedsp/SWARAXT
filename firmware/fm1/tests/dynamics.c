/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Exercise the same audio callback, controls, MIDI ownership and snapshot as the FM-1. */
#define _GNU_SOURCE
#define main host_main
#include "swara.c"
#undef main
#include <time.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static int peak;
static int32_t block[512];
static void pump(void) {
    publish();
    memset(block,0,sizeof block);
    app_audio(block,256);
    for(int i=0;i<512;i+=2){
        assert(block[i]==block[i+1]);
        assert(abs(block[i])<29491);
        if(abs(block[i])>peak) peak=abs(block[i]);
    }
}
static void keys(void) {
    play(0,127);pump();assert(quiet());
    play(53,45);pump();assert(voice.gate);
    play(76,127);pump();assert(mono.patch.note==76);
    play(76,32);pump();assert(mono.count==2 && mono.patch.velocity==32);
    stop(76);pump();assert(mono.patch.note==53 && mono.patch.velocity==45);
    stop(53);pump();assert(!voice.gate && !quiet());
    play(69,100);pump();assert(voice.gate && voice.vca);
    mk_pedal(1);mk_note(0,69,0);pump();assert(voice.gate);
    mk_pedal(0);pump();assert(!voice.gate);
    for(int i=0;i<20;i++)pump();
    assert(quiet());
    for(unsigned rep=0;rep<8;rep++){
        for(unsigned n=0;n<128;n++)for(unsigned bit=0;bit<32;bit++)
            incoming_note(1u<<bit,n,1+((rep+bit+n)%127));
        pump();assert(mono.count==127 && mono.patch.note==127);
        for(unsigned bit=0;bit<31;++bit)clear_owner(1u<<bit);
        pump();assert(mono.count==127 && any_midi());
        clear_owner(1u<<31);pump();
        assert(!mono.count && !any_midi() && !voice.gate);
    }
    for(unsigned i=0;i<128;i++) {
        play(79,127);mono.patch.attack=i;mono.patch.decay=127-i;
        mono.patch.sustain=i;mono.patch.release=i;mono.patch.timbre=i;
        mono.patch.range=(int)(i%49)-24;
        midi_bend=i&1?8191:-8192;midi_mod=127;
        click_on=1;app_tick(0,i);pump();
        stop(79);pump();
    }
    midi_vol=0;play(69,100);pump();pump();
    for(unsigned i=0;i<512;++i)assert(!block[i]);
    midi_vol=127;clear_all();pump();
    assert(quiet() && !mono.count && !any_midi());
    for(int i=0;i<512;++i)assert(!block[i]);
    page_to(OSC1);host_enc[ENC_KNOB2]=200;host_enc[ENC_KNOB3]=-100;controls(0);
    assert(mono.patch.range==-24 && mono.patch.timbre==127);
    page_to(ENV2);
    for(int i=0;i<4;i++)host_enc[ENC_KNOB1+i]=-200;
    controls(0);assert(!(mono.patch.attack|mono.patch.decay|mono.patch.sustain|mono.patch.release));
    page_to(HOME);host_enc[ENC_KNOB4]=-90;controls(0);
    assert(mono.patch.timbre==37 && !dirty);
    printf("PASS priority, retrigger, pedal, 32768 admissions, panic, ranges, CC7, click peak %d\n",peak);
}
static void stress(void) {
    double maxdc=0;
    int err=0,maxsample=0;
    for(int n=1;n<128;n++) for(int t=0;t<=127;t+=t==0?64:63) {
        SwVoice v=SW_INIT,ref=SW_INIT;
        SwControls c=SW_DEFAULTS;
        c.gate=1;c.note=n;c.timbre=t;c.velocity=127;
        int64_t sum=0;
        int32_t a=0,b=0;
        unsigned native=0;
        for(unsigned i=1;i<=88200;i++){
            int32_t x=sw_frame(&v,&c,0);
            uint64_t phase=(uint64_t)i*20000;
            if(phase/22491>native) {
                ++native;a=b;b=sw_native(&ref,&c,0);
            }
            double mix=a+(b-a)*((phase%22491)/22491.);
            int diff=abs(x-(int)lround(mix));
            if(diff>err)err=diff;
            assert(diff<=2 && native==phase/22491);
            if(i>44100)sum+=x;
            if(abs(x)>maxsample)maxsample=abs(x);
        }
        double dc=fabs((double)sum)/(44100.*32768.);
        if(dc>maxdc)maxdc=dc;
        assert(dc<.01 && maxsample<29491);
    }
    printf("PASS 381 sustained probes / 33604200 frames, max linear error %d PCM, peak %d, worst DC %.7f FS\n",err,maxsample,maxdc);
    SwControls c=SW_DEFAULTS;
    SwVoice v=SW_INIT;
    c.gate=1;c.note=69;
    int32_t ref[441];
    for(int pass=0;pass<2;pass++){
        v=(SwVoice)SW_INIT;
        for(int i=0;i<441;i++){
            int32_t y=sw_frame(&v,&c,0);
            if(!pass)ref[i]=y;else assert(y==ref[i]);
        }
    }
    for(int j=0;j<128;j++){
        c.attack=c.decay=c.release=j;c.sustain=127-j;
        c.gate=1;c.strike++;
        for(int stage=SW_ATTACK;stage<=SW_RELEASE;stage++) {
            if(stage==SW_SUSTAIN) { assert(v.stage==SW_SUSTAIN);c.gate=0;continue; }
            unsigned duration=65536u/lut_res_env_portamento_increments[j]+(65536u%lut_res_env_portamento_increments[j]!=0);
            for(unsigned k=0;k<duration;k++) sw_control(&v,&c,0);
            assert(v.stage==stage+1);
        }
        assert(!v.vca && !v.value && !v.gate);
    }
    printf("PASS deterministic reset, all 128 A/D/R durations, sustain entry and exact release to zero\n");
}
static uint64_t ns(clockid_t id) {
    struct timespec t;
    assert(!clock_gettime(id,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
enum { RUN=20000 };
static uint64_t costs[RUN];
static int compare(const void *a,const void *b) {
    uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}
static void bench(void) {
    mono=(Mono){SW_DEFAULTS,{0},{0},0,0};
    click_on=1;midi_mod=127;
    int64_t check=0;
    uint64_t cpu=ns(CLOCK_THREAD_CPUTIME_ID);
    for(unsigned i=0;i<RUN;i++){
        play(29+i%75,100);
        mono.patch.timbre=i%128;
        app_tick(0,i%128);
        publish();
        memset(block,0,sizeof block);
        uint64_t start=ns(CLOCK_MONOTONIC);
        app_audio(block,256);
        costs[i]=ns(CLOCK_MONOTONIC)-start;
        check+=block[30];
    }
    cpu=ns(CLOCK_THREAD_CPUTIME_ID)-cpu;
    qsort(costs,RUN,sizeof *costs,compare);
    printf("Host only 20000 x 256 frames wall ns p50=%llu p99=%llu maximum=%llu thread_cpu_ms=%.3f thread_audio_budget_pct=%.5f checksum=%lld\n",
        (unsigned long long)costs[RUN/2],(unsigned long long)costs[RUN*99/100],
        (unsigned long long)costs[RUN-1],cpu/1e6,cpu/1e9*44100./(RUN*256)*100.,(long long)check);
}
int main(int argc,char **argv){
    (void)argv;
    if(argc>1)bench();else { keys();stress(); }
}
