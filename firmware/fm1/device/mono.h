/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Foreground only. Owners and pedal are managed by the kit. Unique pitches
 * are ordered by last admission, so a held note survives any newer release. */
#pragma once
#include "swara.h"

typedef struct {
    SwControls patch;
    uint8_t order[128], velocity[128];
    uint32_t count, panic;
} Mono;
static Mono mono = {SW_DEFAULTS,{0},{0},0,0};
static uint32_t last_note=255;

static void remove_pitch(uint32_t n) {
    for(uint32_t i=0;i<mono.count;++i) {
        if(mono.order[i]!=n) continue;
        --mono.count;
        for(;i<mono.count;++i) mono.order[i]=mono.order[i+1];
        break;
    }
}
static void play(uint32_t n,uint32_t velocity) {
    /* SWARA's default Part::Tune(0) is the silent sentinel in Voice::NoteOn. */
    if(!n || n>127 || !velocity || velocity>127) return;
    remove_pitch(n);
    mono.order[mono.count++]=(uint8_t)n;
    mono.velocity[n]=(uint8_t)velocity;
    mono.patch.note=(uint8_t)n;
    mono.patch.velocity=(uint8_t)velocity;
    mono.patch.gate=1;
    ++mono.patch.strike;
    last_note=n;
#ifdef SWARA_F05
    entered_note(n,velocity);
#endif
}
static void stop(uint32_t n) {
    remove_pitch(n);
    if(!mono.patch.gate || n!=mono.patch.note) return;
    if(!mono.count) { mono.patch.gate=0; return; }
    uint8_t next=mono.order[mono.count-1];
    mono.patch.note=next;
    mono.patch.velocity=mono.velocity[next];
    ++mono.patch.strike;
    last_note=next;
}
static void all_off(void) {
    mono.count=0;
    mono.patch.gate=0;
    ++mono.panic;
}
