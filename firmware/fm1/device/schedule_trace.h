/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Optional single-core tracing. No queue, output, or control dependencies.
 * Only the foreground writes the worst record. The ISR writes a new header
 * only when a new job is published. Even if interrupted just after done,
 * the worker still owns the other header until its next service call. */
#pragma once
enum { ST_LOOP,ST_PLATFORM,ST_USB,ST_ADC,ST_CLOCK,ST_KEYS,ST_EDIT,ST_MIDI,
       ST_SNAPSHOT,ST_LED,ST_DRAW,ST_CLEAR,ST_TEXT,ST_BLIT,ST_IDLE,ST_WAIT };
enum { LIMIT_CLASSIC=4, LIMIT_IRQ=5 };
typedef struct {
    uint32_t id,app,post,irq,stage,timer,services,overrun;
} TraceHeader;
typedef struct {
    TraceHeader header;
    uint32_t enter,end,published,site,owned,valid;
} TraceRecord;
static volatile TraceHeader trace_header[2];
static volatile uint32_t trace_stage,trace_pending,trace_open,trace_slot;
static volatile uint32_t trace_counts[6],trace_first,trace_id,trace_ticks,trace_location;
static TraceRecord trace_peak;
static volatile uint32_t trace_lost;
#define SCHED_STAGE(x) (trace_stage=(x))
// Only the audio interrupt writes the refusal counters. First reason is
// sticky across bypass, even when no new job could be posted.
static inline void trace_issue(unsigned reason,uint32_t id,uint32_t ticks){
    ++trace_counts[reason];
    if(!trace_first){
        trace_id=id;trace_ticks=ticks;trace_location=trace_stage;
        trace_first=reason;
    }
}
static inline void trace_post(uint32_t id,uint32_t app,uint32_t post){
    unsigned slot=id&1u;
    volatile TraceHeader *h=&trace_header[slot];
    h->id=id;h->app=app;h->post=post;h->stage=trace_stage;
    h->timer=h->services=0;
    trace_slot=slot;trace_pending=1;
}
static inline void trace_irq_end(uint32_t end,uint32_t elapsed){
    uint32_t id=trace_pending?trace_header[trace_slot].id:0;
    if(trace_pending){
        volatile TraceHeader *h=&trace_header[trace_slot];
        h->irq=end;h->overrun=elapsed>=139320u;
        trace_pending=0;trace_open=1;
    }
    if(elapsed>=139320u)trace_issue(LIMIT_IRQ,id,elapsed);
}
// TIMER5 outranks audio and foreground. Measure only its C body during
// the gap. This excludes the ISR wrapper. USB/TRS bits denote polls.
static inline void trace_timer(uint32_t elapsed,uint32_t polls){
    volatile TraceHeader *h=&trace_header[trace_slot];
    h->timer+=elapsed;h->services|=polls|4u;
}
static inline void trace_finish(unsigned id,uint32_t enter,uint32_t end,
                                uint32_t published,unsigned owned,unsigned valid){
    const volatile TraceHeader *h=&trace_header[id&1u];
    if(!owned){++trace_lost;return;}
    // Use the same ownership test and strict maximum as cloud_span.
    TraceRecord *r=&trace_peak;
    if(r->owned && end-h->app<=r->end-r->header.app)return;
    // Explicit word stores keep the PI32v2 worker free of a memcpy call.
    r->header.id=h->id;r->header.app=h->app;r->header.post=h->post;
    r->header.irq=h->irq;r->header.stage=h->stage;r->header.timer=h->timer;
    r->header.services=h->services;r->header.overrun=h->overrun;
    r->enter=enter;r->end=end;r->published=published;
    r->site=trace_stage;r->owned=owned;r->valid=valid;
}
