/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * One-shot startup audio. Foreground decodes the ROM into a small FIFO.
 * The IRQ reads only resident samples and touches no flash storage. */
#pragma once
#include <stdint.h>
#include "startup_rom.h"

enum { STARTUP_FIFO = 2048, STARTUP_BLOCK = 256, STARTUP_STABLE = 29 };
enum { STARTUP_WAIT, STARTUP_PLAY, STARTUP_STOP };
enum { JACK_UNKNOWN, JACK_BLOCKED, JACK_SETTLING, JACK_READY };
typedef struct {
    int16_t samples[STARTUP_FIFO];
    volatile uint32_t read, written;
    uint32_t encoded;                // Foreground-owned decoder cursor.
    int32_t sample, slope;
    volatile uint32_t intent, done, jack;
    unsigned stable;                // Audio-owned debounce.
} StartupAudio;
static StartupAudio startup_audio;

static inline void startup_barrier(void) {
    __asm__ volatile("" ::: "memory");
}
static inline void startup_cancel(void) {
    startup_audio.intent = STARTUP_STOP;
}
static void startup_fill(void) {
    StartupAudio *s = &startup_audio;
    if (s->intent == STARTUP_STOP || s->done) return;
    uint32_t write = s->written;
    uint32_t read = s->read;
    startup_barrier();
    // Decode at most a full FIFO per foreground service, even on first boot.
    while (write - read < STARTUP_FIFO && write < STARTUP_FRAMES) {
        uint8_t code = startup_rom[s->encoded++];
        int32_t next;
        if (code == 128) {
            unsigned lo = startup_rom[s->encoded++];
            unsigned hi = startup_rom[s->encoded++];
            unsigned word = lo | (hi << 8);
            next = (int32_t)word - (word >= 32768u ? 65536 : 0);
        } else {
            const int32_t error = (int32_t)code - (code > 128 ? 256 : 0);
            next = s->sample + s->slope + error;
        }
        s->slope = next - s->sample;
        s->sample = next;
        s->samples[write & (STARTUP_FIFO - 1)] = (int16_t)next;
        ++write;
    }
    startup_barrier();
    s->written = write;
}

static inline void startup_begin(void) {
    // A previous cancellation or unqualified jack must remain silent.
    if (startup_audio.intent == STARTUP_WAIT && !startup_audio.done &&
        startup_audio.jack == JACK_READY &&
        startup_audio.written >= STARTUP_BLOCK)
        startup_audio.intent = STARTUP_PLAY;
    else startup_cancel();
}
static __attribute__((noinline)) void startup_render(int32_t *out, unsigned frames,
                                                      int32_t master, int speaker, int activity) {
    StartupAudio *s = &startup_audio;
    if (s->done) return;
    if (s->intent == STARTUP_STOP || activity) {
        s->done = 1;
        return;
    }
    if (s->intent == STARTUP_WAIT) {
        if (!speaker) {
            s->stable = 0;
            s->jack = JACK_BLOCKED;
        } else {
            if (s->stable < STARTUP_STABLE) ++s->stable;
            s->jack = s->stable == STARTUP_STABLE ? JACK_READY : JACK_SETTLING;
        }
        return;
    }
    if (!speaker) {
        s->done = 1;
        return;
    }
    // Existing output has already gone to the USB capture. Never mix with
    // played audio, or render after the first real activity.
    for (unsigned i = 0; i < frames * 2; ++i) {
        if (out[i]) {
            s->done = 1;
            return;
        }
    }
    uint32_t read = s->read;
    uint32_t count = STARTUP_FRAMES - read;
    if (count > frames) count = frames;
    uint32_t available = s->written - read;
    startup_barrier();
    if (available < count) {
        // A delayed foreground cannot replay or stretch this sound.
        s->done = 1;
        return;
    }
    for (unsigned i = 0; i < count; ++i) {
        int32_t v = ((int32_t)s->samples[(read + i) & (STARTUP_FIFO - 1)] * master) >> 12;
        out[2*i] = v;
        out[2*i+1] = v;
    }
    startup_barrier();
    s->read = read + count;
    if (s->read == STARTUP_FRAMES) s->done = 1;
}
