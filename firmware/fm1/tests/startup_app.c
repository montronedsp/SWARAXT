/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Exercise the real platform IRQ after its USB tap, plus the visual handshake.
 * All jack and timer observations in this test are simulated. */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define HALF_WORDS (2*HALF_FRAMES)
#define FM1_AUDIO_HALF 1
#define UAC_ONLY(x) x
static int in_audio;
static int speaker = 1;
static int32_t usb_pcm[HALF_WORDS];
static unsigned pending=1, acked,taps;
static uint32_t fm1_ticks(void){return 0;}
static int fm1_audio_pending(void){return pending;}
static void fm1_audio_ack_aux(unsigned p){assert(p==pending);}
static int fm1_audio_free_half(void){return 0;}
static void fm1_audio_ack_half(void){++acked;}
static int fm1_startup_speaker(void){return speaker;}
static void uac_render_start(void){taps=0;memset(usb_pcm,0,sizeof usb_pcm);}
static void uac_tap(int32_t *p,unsigned n){
    assert(n==32 && taps+n<=HALF_FRAMES);
    memcpy(usb_pcm+2*taps,p,n*2*sizeof *p);taps+=n;
}
#include "irq.inc"
static void tick(void){
    fm1_alnk0_irq();
    assert(!in_audio && taps==256);
}
static void silent(void){
    for(unsigned i=0;i<HALF_WORDS;i++)assert(!abuf[i] && !usb_pcm[i]);
}
static void reset(void){
    memset(&startup_audio,0,sizeof startup_audio);
    speaker=1;
    fm1_in.notes=fm1_in.buttons=0;
    master_q12=4096;
    startup_fill();
}
static void ready(void){
    for(unsigned i=0;i<STARTUP_STABLE;i++){tick();silent();}
    assert(startup_audio.jack==JACK_READY && !startup_audio.read);
}
int main(int argc,char **argv){
    assert(argc==2);
    apply();instrument_boot();scan_library();publish();
    reset();
    ready();
    FILE *f=fopen(argv[1],"wb");assert(f);
    startup_begin();
    for(unsigned i=0;i<STARTUP_FRAMES;i+=HALF_FRAMES){
        startup_fill();
        tick();
        unsigned count=STARTUP_FRAMES-i;
        if(count>HALF_FRAMES)count=HALF_FRAMES;
        for(unsigned j=0;j<HALF_FRAMES;j++){
            assert(!usb_pcm[j*2] && !usb_pcm[j*2+1]);
            assert(abuf[2*j]==abuf[2*j+1]);
            if(j<count){int16_t sample=(int16_t)(abuf[j*2]/128);assert(fwrite(&sample,2,1,f)==1);}
            else assert(!abuf[2*j]);
        }
    }
    assert(!fclose(f) && startup_audio.done && startup_audio.read==STARTUP_FRAMES);
    assert(startup_audio.encoded==sizeof startup_rom);
    for(unsigned i=0;i<8;i++){tick();silent();}
    puts("PASS full 44.1 kHz PCM replay through the physical output, USB tap remains silent, no retrigger");
    reset();speaker=0;for(int i=0;i<40;i++){tick();silent();}
    startup_begin();tick();silent();assert(startup_audio.done && !startup_audio.read);
    reset();for(int i=0;i<28;i++)tick();
    assert(startup_audio.jack==JACK_SETTLING);
    speaker=0;tick();speaker=1;tick();startup_begin();tick();silent();
    assert(startup_audio.done && !startup_audio.read);
    reset();ready();startup_begin();tick();speaker=0;tick();silent();assert(startup_audio.done);
    speaker=1;tick();silent();
    reset();ready();startup_begin();tick();fm1_in.buttons=1;tick();silent();assert(startup_audio.done);fm1_in.buttons=0;
    reset();ready();startup_begin();tick();fm1_in.notes=1;tick();silent();assert(startup_audio.done);fm1_in.notes=0;
    reset();ready();startup_begin();tick();startup_cancel();tick();silent();assert(startup_audio.done);
    reset();ready();startup_begin();
    for(unsigned i=0;i<STARTUP_FIFO/HALF_FRAMES;i++)tick();
    tick();silent();assert(startup_audio.done && startup_audio.read==STARTUP_FIFO);
    reset();ready();startup_begin();master_q12=0;
    tick();silent();assert(startup_audio.read==HALF_FRAMES);
    // Inject ordinary app output and verify the startup helper preserves it.
    int32_t music[HALF_WORDS]={0};music[77]=42;
    startup_render(music,HALF_FRAMES,4096,1,0);
    assert(startup_audio.done && music[77]==42);
    for(unsigned i=0;i<HALF_WORDS;i++)if(i!=77)assert(!music[i]);
    puts("PASS plugged, bouncing/unknown, hot insertion, panel notes, buttons, cancellation, underrun and master mute");
    reset();
    splash_active=1;splash_sync_pending=1;splash_moved=0;splash_start=100;fm1_ms=100;
    assert(splash_draw(1) && splash_sync_pending && !startup_audio.intent);
    ready();
    fm1_ms=270;
    assert(splash_draw(0) && !splash_sync_pending && splash_start==270 && startup_audio.intent==STARTUP_PLAY);
    fm1_ms=2169;assert(splash_draw(0));
    fm1_ms=2170;assert(!splash_draw(0) && startup_audio.intent==STARTUP_STOP);
    reset();splash_active=1;splash_sync_pending=1;splash_moved=0;splash_start=3000;fm1_ms=3000;
    assert(splash_draw(1) && splash_sync_pending);
    fm1_ms=3200;assert(splash_draw(0) && !splash_sync_pending && startup_audio.intent==STARTUP_STOP);
    reset();splash_active=1;splash_sync_pending=1;splash_moved=1;fm1_ms=3300;splash_start=fm1_ms;
    assert(!splash_draw(0) && startup_audio.intent==STARTUP_STOP);
    puts("PASS nonblocking initial frame, sync begins when qualified, 1.900 s timeout, silent fallback and skip");
}
