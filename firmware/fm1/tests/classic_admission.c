// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
// Compile this harness against B and C. A synthetic fault is a control,
// not evidence about the cause of the owner's hardware reading.
#define main simulator_main
#include "swara.c"
#include "filter_control.h"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int32_t pcm[512];
static void render(void){
    publish();
    memset(pcm,0,sizeof pcm);
    app_audio(pcm,256);
}
int main(void){
    page_to(MODE_PAGE);
    host_enc[MODE_ENCODER]=1;
    controls(0);
    render();
    assert(classic_running && !filter_trip && voice.remaining && !mono.patch.gate);
    assert(!board.excited && !voice.vca);
    printf("Clean idle before injection, gate %u VCA %u excited %u\n",mono.patch.gate,voice.vca,board.excited);
    engine_audio.block[40-voice.remaining]=129;
    render();
    assert(!voice.vca && !mono.patch.gate);
    printf("Injected one +1 mixer byte before a note, gate %u VCA %u excited %u\n",mono.patch.gate,voice.vca,board.excited);
#ifdef SWARA_F03_COMPACT
    assert(!board.excited && !first_note);
#else
    assert(board.excited);
#endif
    play(60,100);render();
    assert(board.excited && voice.vca);
    puts("A real note admits processing");
}
