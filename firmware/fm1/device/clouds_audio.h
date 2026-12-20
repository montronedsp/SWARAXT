/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * One core. The audio ISR preempts the foreground, never the reverse.
 * Only the stereo return is one audio block late. Dry and click stay live. */
#pragma once
#include "clouds_native.h"
static CloudPatch space=CLOUD_DEFAULT,space_slots[2];
enum { CLOUD_FRAMES=256, WET_ISR=1, WET_LATE=2, WET_WORK=3 };
_Static_assert(HALF_FRAMES==CLOUD_FRAMES,"Clouds requires one 256-frame hardware half");
static volatile uint32_t cloud_peak,cloud_trip,cloud_busy;
static volatile uint32_t cloud_trip_ticks,cloud_span;
static uint32_t cloud_sent; // ISR only, timestamp of the last post

// One outstanding block, no backlog. The ISR writes posted, the foreground
// writes done. Both are aligned word stores. A compiler barrier separates
// the payload from each publication on this single-core, in-order target.
// Cancellation never recycles an in-flight job. A fresh job resets the tank.
static volatile uint32_t cloud_posted,cloud_done;
static int16_t cloud_input[2][CLOUD_FRAMES];
static struct {
    CloudPatch patch;
    unsigned reset,valid;
    uint32_t started,cost;
    CloudStereo wet[CLOUD_FRAMES];
} cloud_job;

// Foreground only. Run at most one block per poll, including LCD DMA waits.
// An interrupt that overtakes the worker refuses the entire late block.
static NativeCloud cloud_bus;
static int16_t cloud_delay[CLOUD_WORDS];
static uint8_t cloud_low[CLOUD_WORDS/2]
#ifndef DINGHY_HOST
    __attribute__((section(".pool.clouds"),aligned(4)))
#endif
    ;
static __attribute__((noinline)) void cloud_service(void){
    uint32_t id=cloud_done;
    if(id==cloud_posted)return;
    __asm__ volatile("" ::: "memory");
#ifdef SWARA_SCHED_TRACE
    trace_open=0;
#endif
    uint32_t before=profile_ticks();
    NativeCloud *b=&cloud_bus;
    CloudMemory delay={cloud_delay,cloud_low};
    const int16_t *input=cloud_input[id&1u];
    int time=cloud_time(cloud_job.patch.decay),lp=native_pole[cloud_job.patch.damp];
    if(cloud_job.reset)native_init(b,time,lp);
    unsigned i;
    for(i=0;i<CLOUD_FRAMES;i++){
#if defined(DINGHY_HOST) && defined(CLOUD_TEST_INTERRUPT)
        CLOUD_TEST_INTERRUPT(i);
#endif
        if(!(i&7u) && (!cloud_busy || profile_ticks()-before>=96000u))break;
        cloud_job.wet[i]=native_tick(b,&delay,input[i],time,lp);
    }
    uint32_t end=profile_ticks();
    uint32_t cost=end-before;
    cloud_job.cost=cost;
    // From app_audio entry through dry processing, queue wait and worker.
    // Ignore a job that lost ownership while the interrupt preempted it.
    uint32_t span=end-cloud_job.started;
#ifdef SWARA_SCHED_TRACE
    unsigned owned=cloud_busy;
    if(owned && span>cloud_span)cloud_span=span;
#else
    if(cloud_busy && span>cloud_span)cloud_span=span;
#endif
    cloud_job.valid=i==CLOUD_FRAMES && cost<96000u;
    if(cloud_busy && cost>cloud_peak)cloud_peak=cost;
    __asm__ volatile("" ::: "memory");
#ifdef SWARA_SCHED_TRACE
    unsigned valid=cloud_job.valid;
#endif
    cloud_done=id+1;
#ifdef SWARA_SCHED_TRACE
    // First timestamp after release. Never read a reusable job after done.
    trace_finish(id+1,before,end,profile_ticks(),owned,valid);
#endif
}

#ifdef SWARA_SCHED_RETRY
// Keep the full peripheral reset interval. Only foreground hot-plug
// retries can get here. No USB, MIDI, display or snapshot re-entry.
static void retry_settle(void){
    uint32_t start=trial_ticks();
    while(trial_ticks()-start<25u*1000u*24u){
        if(cloud_posted!=cloud_done)cloud_service();
    }
}
#endif

// ISR only. Mix the preceding completed return against this block's dry
// sample before adding the independent click. Never wait for the worker.
static CloudStereo cloud_last;
static int cloud_level;
static inline void cloud_cancel(void){
    cloud_busy=0;
    cloud_level=0;
    cloud_last=(CloudStereo){0,0};
}
static inline int cloud_admit(CloudPatch p,int panic){
    if(!p.on){cloud_trip=0;cloud_trip_ticks=0;}
    if(panic || filter_trip || cloud_trip){
        cloud_cancel();
        return 0;
    }
    return p.on || cloud_busy;
}
static __attribute__((noinline)) void cloud_render(int32_t *out,CloudPatch p,uint32_t start){
    uint32_t id=cloud_posted;
    const int16_t *input=cloud_input[id&1u];
    int ready=id==cloud_done;
    __asm__ volatile("" ::: "memory");
    // A canceled worker can finish after panic. Start again only when
    // ownership has returned. Never consume a canceled generation.
    if(!cloud_busy && !ready)return;
    int fault=!ready?WET_LATE:cloud_busy && !cloud_job.valid?WET_WORK:0;
    if(cloud_busy && !fault){
        int target=p.on?cloud_mix(p.mix):0;
        for(unsigned i=0;i<CLOUD_FRAMES;i++){
            if(!(i&7u) && profile_ticks()-start>=96000u){fault=WET_ISR;break;}
            int dry=input[i];
            CloudStereo *w=&cloud_job.wet[i];
            cloud_level=cloud_move(cloud_level,target,80);
            w->l=cloud_headroom(dry+cloud_mul(w->l-dry,cloud_level))-dry;
            w->r=cloud_headroom(dry+cloud_mul(w->r-dry,cloud_level))-dry;
        }
    }
    uint32_t now=profile_ticks();
    if(fault || now-start>=96000u){
        // Never inspect the unfinished worker payload on a late return.
        // LAG shows the time available from posting to the next ISR entry.
        cloud_trip_ticks=fault==WET_LATE?start-cloud_sent:
                         fault==WET_WORK?cloud_job.cost:now-start;
        cloud_trip=fault?fault:WET_ISR;
#ifdef SWARA_SCHED_TRACE
        trace_issue(cloud_trip,cloud_busy?id:0,cloud_trip_ticks);
#endif
        for(unsigned j=0;j<64;j++){
            int dry=input[j];
            out[2*j]+=cloud_bound(dry+(cloud_last.l*(int)(63-j)>>6),24575)-dry;
            out[2*j+1]+=cloud_bound(dry+(cloud_last.r*(int)(63-j)>>6),24575)-dry;
        }
        cloud_cancel();
        return;
    }
    if(cloud_busy){
        for(unsigned j=0;j<CLOUD_FRAMES;j++){
            out[2*j]+=cloud_job.wet[j].l;
            out[2*j+1]+=cloud_job.wet[j].r;
        }
        cloud_last=cloud_job.wet[CLOUD_FRAMES-1];
    }
    if(!p.on){cloud_cancel();return;}
    cloud_job.reset=!cloud_busy;
    cloud_job.patch=p;
    cloud_job.started=start;
    cloud_busy=1;
    __asm__ volatile("" ::: "memory");
    cloud_sent=profile_ticks();
    cloud_posted=id+1;
#ifdef SWARA_SCHED_TRACE
    trace_post(id+1,start,cloud_sent);
#endif
}
