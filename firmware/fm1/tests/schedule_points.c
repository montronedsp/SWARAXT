/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Synthetic clocks test arithmetic and ordering only. No timing predictions. */
#include <assert.h>
#include <stdint.h>
static void inject(unsigned);
#define CLOUD_TEST_INTERRUPT(i) inject(i)
#define main host_main
#include "swara.c"
#undef main
static int32_t pcm[512];
static unsigned worker_ticks;
static void inject(unsigned i){
    if(i==255)simulated_cost+=worker_ticks;
}
static void post(uint32_t app,uint32_t duration){
    space.on=1;simulated_cost=app+duration;
    cloud_render(pcm,space,app);
    assert(cloud_busy && cloud_posted==cloud_done+1 && !cloud_trip);
}
#ifdef SWARA_SCHED_TRACE
static void job(uint32_t t,uint32_t delay,uint32_t work){
    SCHED_STAGE(ST_TEXT);post(t,60000);
    assert(trace_pending);
    trace_irq_end(t+71000,71100);
    assert(trace_open && !trace_pending);
    trace_timer(105,1);trace_timer(308,2);
    SCHED_STAGE(ST_IDLE);
    simulated_cost=t+71000+delay;worker_ticks=work;
    cloud_service();
    assert(!trace_open && cloud_posted==cloud_done);
}
static void correlation(void){
    uint32_t t=UINT32_MAX-400;
    job(t,23000,22000);
    TraceRecord a=trace_peak;
    assert(a.header.id==1 && a.header.app==t && a.header.post-t==60000);
    assert(a.header.irq-t==71000 && a.enter-t==94000 && a.end-t==116000);
    assert(a.header.stage==ST_TEXT && a.site==ST_IDLE && a.header.timer==413);
    assert(a.header.services==7 && a.owned && a.valid && a.published==a.end);
    assert(cloud_span==116000 && cloud_peak==22000);
    page_to(TIMING);confirmed();assert(trace_page==1);
    screen(1);
    job(440000,1000,31000); // Larger worker peak, smaller End.
    assert(cloud_peak==31000 && !memcmp(&trace_peak,&a,sizeof a));
    job(810000,33000,20000);
    assert(trace_peak.header.id==3 && trace_peak.end-810000==124000);
    confirmed();screen(1);assert(trace_page==2 && !memcmp(&trace_view,&a,sizeof a));
    // The following post at the release boundary must use the other slot.
    trace_post(4,2000,3000);trace_irq_end(4000,2100);
    trace_finish(3,914000,936000,936100,1,1);
    assert(trace_peak.header.id==3 && trace_peak.header.app==810000);
    assert(trace_peak.published==936100);
    // Wet refusal while the worker is still pending. No new owned maximum.
    post(1000000,45000);trace_irq_end(1050000,50500);
    simulated_cost=1140000;cloud_render(pcm,space,simulated_cost);
    assert(cloud_trip==WET_LATE && trace_first==WET_LATE && trace_id==4);
    cloud_service();assert(trace_lost==1 && trace_peak.header.id==3);
    space.on=0;assert(!cloud_admit(space,0));
    job(1300000,1000,96000);
    assert(trace_peak.owned && !trace_peak.valid && trace_peak.header.id==5);
    cloud_render(pcm,space,simulated_cost);assert(trace_counts[WET_WORK]==1);
    space.on=0;assert(!cloud_admit(space,0));
    space.on=1;simulated_cost=96000;cloud_render(pcm,space,0);
    assert(trace_counts[WET_ISR]==1 && trace_first==WET_LATE);
    trace_irq_end(123,139319);assert(!trace_counts[LIMIT_IRQ]);
    trace_irq_end(124,139320);assert(trace_counts[LIMIT_IRQ]==1);
    Snapshot s={0};classic_running=1;trial_sample(&s,0,0,0,pcm);
    assert(filter_trip==1 && trace_counts[LIMIT_CLASSIC]==1);
    confirmed();screen(1);assert(trace_page==3);
    confirmed();screen(1);assert(!trace_page);
    confirmed();page_to(HOME);assert(!trace_page);
    puts("PASS correlated End peak, different maxima, timer wrap, frozen page, alternate header, canceled/invalid jobs, five refusal and deadline classes");
}
#endif
#ifdef SWARA_F12_RC
static void timing_pixels(unsigned y,unsigned h){
    for(unsigned i=0;i<240*h;i++)assert(fb[240*y+i]==swap16(cv_px[i]));
}
static void timing_summary(void){
    page_to(TIMING);
    screen(1);
    cv_begin(240,58,INK);
    center(0,8,240,&FONT_S,"ISR max --",AMBER);
    center(0,33,240,&FONT_S,"End max --",C_WHITE);
    timing_pixels(70,58);

    peak_ticks=3756u*24;cloud_span=4787u*24;cloud_peak=957u*24;
    screen(0);
    cv_begin(240,58,INK);
    center(0,8,240,&FONT_S,"ISR max 3756 us 64%",AMBER);
    center(0,33,240,&FONT_S,"End max 4787 us 82%",C_WHITE);
    timing_pixels(70,58);
    cv_begin(240,48,INK);
    center(0,2,240,&FONT_S,"Wet max 957 us 16%",C_WHITE);
    center(0,25,240,&FONT_S,"No faults",C_WHITE);
    timing_pixels(128,48);

    missed=1;filter_trip=1;cloud_trip=WET_LATE;
    screen(0);
    cv_begin(240,48,INK);
    center(0,2,240,&FONT_S,"Wet max 957 us 16%",C_WHITE);
    center(0,25,80,&FONT_S,"OVERRUN",AMBER);
    center(80,25,80,&FONT_S,"LOAD",AMBER);
    center(160,25,80,&FONT_S,"WET LAG",AMBER);
    timing_pixels(128,48);

    missed=filter_trip=cloud_trip=0;
    peak_ticks=cloud_span=cloud_peak=0;
    screen(0);
    puts("PASS compact TIMING values, percentages and simultaneous fault indicators");
}
#endif
static void strips(void){
    page_to(TIMING);
    screen(1);
    for(unsigned i=0;i<256;i++){
        unsigned k=i&3;
        host_enc[ENC_KNOB1+k]=(i&4)?-1:1;
        controls(0);screen(0);
        uint16_t *strip=fb+240*176;
        static uint16_t unchanged[240*64];
        memcpy(unchanged,strip,sizeof unchanged);
        // Poison only the mock LCD to distinguish a redundant identical transfer.
        memset(strip,0x55,sizeof unchanged);
        peak_ticks+=24;missed=i>=128;screen(0);
#ifdef SWARA_SCHED_REDRAW
        for(unsigned j=0;j<240*64;j++)assert(strip[j]==0x5555);
#else
        assert(!memcmp(strip,unchanged,sizeof unchanged));
#endif
        screen(1);assert(!memcmp(strip,unchanged,sizeof unchanged));
    }
    puts("PASS 256 peak changes, LFO controls and forced redraw equivalence");
}
#ifdef SWARA_SCHED_SERVICE
static void service(void){
    post(0,100);
    unsigned revision=current,reads=mq_r;
    idle_ok=0;cv_begin(240,58,INK);assert(cloud_done!=cloud_posted);
    idle_ok=1;cv_begin(240,58,INK);assert(cloud_done==cloud_posted);
    post(400,100);cv_text(1,1,&FONT_S,"Amber",C_WHITE);
    assert(cloud_done==cloud_posted);
    post(800,100);cv_blit(0,30);
    assert(cloud_done==cloud_posted && cloud_bus.core.age==3*256);
    assert(current==revision && mq_r==reads);
    idle_ok=0;
#ifdef SWARA_SCHED_EARLY
    post(1200,100);yield_wet();yield_wet();
    assert(cloud_done==cloud_posted && cloud_bus.core.age==4*256);
    assert(current==revision && mq_r==reads);
#endif
    space.on=0;cloud_cancel();
    puts("PASS worker on clear, text and transfer, disabled outside draw, no MIDI drain or snapshot publication");
}
#endif
int main(int argc,char **argv){
    (void)argc;(void)argv;
    apply();instrument_boot();scan_library();publish();
#ifdef SWARA_F12_RC
    timing_summary();
#endif
    strips();
#ifdef SWARA_SCHED_TRACE
#ifdef SWARA_SCHED_SERVICE
    // Fault injection latches the load guard. Exercise yield points in
    // a separate cold process, without clearing a live fault in the test.
    if(argc==2 && !strcmp(argv[1],"service")){
        service();
        return 0;
    }
#endif
    correlation();
#endif
#if defined(SWARA_SCHED_SERVICE) && !defined(SWARA_SCHED_TRACE)
    service();
#endif
    return 0;
}
