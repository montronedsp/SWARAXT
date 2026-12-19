/* SPDX-License-Identifier: GPL-3.0-only
 * SWARA FM F01-D. Copyright 2026 MontroneDSP.
 * Board, clock, beat click and vibrato adapted from zvenson's Dinghy v0.6.1.
 * See LICENSE_PROVENANCE.md. F02 selects the SWARA dual generator. */
#define SWARA_F01_D 1
#ifdef SWARA_F02
#ifdef SWARA_F03
#ifdef SWARA_F07
#define APP_NAME "SWARA XT  /  FM-1"
#elif defined(SWARA_F06)
#define APP_NAME "SWARA FM  /  FACTORY"
#elif defined(SWARA_F05)
#define APP_NAME "SWARA FM  /  PATTERN"
#elif defined(SWARA_F04)
#define APP_NAME "SWARA FM  /  MOTION"
#else
#define APP_NAME "SWARA FM  /  CLASSIC"
#endif
#include <stdint.h>
typedef struct { uint8_t on,cut,res; } FilterPatch;
static FilterPatch filter_patch={0,222,9};
#else
#define APP_NAME "SWARA FM  /  DUAL"
#endif
#include "dual.h"
static DualPatch pair=DUAL_INIT;
static DualAudio engine_audio=DUAL_AUDIO_INIT;
#else
#define APP_NAME "SWARA FM  /  SAW"
#endif
#define STORE_MAGIC 0x314D4653u
#if BOARD_SMK37
#error This application is only for FM-1
#endif
#include <stdint.h>
static void app_idle(void);
static void clock_rt(uint32_t st);
static volatile uint32_t peak_ticks, missed;
#define LCD_IDLE app_idle
#define MIDI_RT_HOOK(st) clock_rt(st)
#include "platform.c"
#ifdef SWARA_F05
static void entered_note(uint32_t note,uint32_t velocity);
static uint8_t restarting;
#endif
#include "mono.h"

static volatile uint32_t click_on;
static uint32_t click_left, click_wait, click_inc, click_ph, vib_ph;

/* The transport click and CC1 control signal only. */
static int32_t aux_sine(uint32_t ph) {
    int32_t x=(int32_t)(ph>>16);
    if(x>=32768) x-=65536;
    int32_t y=(x*(32768-(x<0?-x:x)))>>13;
    y+=((((y*(y<0?-y:y))>>15)-y)*7373)>>15;
    return y>32767?32767:y< -32767?-32767:y;
}
static void app_tick(uint32_t tick,uint32_t ofs) {
#ifdef SWARA_F05
    if(!tick)restarting=1;
#endif
    if(tick%24u || !click_on) return;
    click_wait=ofs;
    click_left=265;
    click_ph=0;
    click_inc=tick%96u?155826907u:233740360u;
}
#define CLOCK_TICK(tick,ofs) app_tick(tick,ofs)
#include "kit_clock.h"
#ifdef SWARA_F05
#include "transport.h"
#endif
static uint8_t panel_note[128];
static void midi_release(uint32_t note);
#define MIDI_NOTE(on,note,vel) ((on)?play(note,vel):midi_release(note))
#ifdef SWARA_F04
#define MIDI_PRESSURE(v) (pair.motion.pressure=(uint8_t)((v)*2u))
static void motion_cc(uint32_t n,uint32_t value){
    if(n==16 || n==17 || n==2 || n==4)
        pair.motion.cc[n>=16?n-16:n==2?2:3]=(uint8_t)(2*value);
}
#define MIDI_CC(n,v) motion_cc(n,v)
#endif
#include "kit_midi.h"
static void midi_release(uint32_t note) {
    if(note<128 && !panel_note[note] && !incoming[note]) stop(note);
}

/* One foreground publisher, one interrupt reader on the same core.
 * The ISR may interrupt a write but foreground never runs inside the ISR.
 * Publish complete state, never a partial event or a pointer to a held key. */
typedef struct {
    SwControls patch;
    uint32_t panic;
#ifdef SWARA_F02
    DualPatch pair;
#ifdef SWARA_F03
    FilterPatch filter;
#endif
#endif
#ifdef SWARA_F05
    uint8_t manual;
#endif
} Snapshot;
#ifdef SWARA_F02
#ifdef SWARA_F03
#ifdef SWARA_F05
static Snapshot slots[2]={{SW_DEFAULTS,0,DUAL_INIT,{0,222,9},0},{SW_DEFAULTS,0,DUAL_INIT,{0,222,9},0}};
#else
static Snapshot slots[2]={{SW_DEFAULTS,0,DUAL_INIT,{0,222,9}},{SW_DEFAULTS,0,DUAL_INIT,{0,222,9}}};
#endif
#else
static Snapshot slots[2]={{SW_DEFAULTS,0,DUAL_INIT},{SW_DEFAULTS,0,DUAL_INIT}};
#endif
#else
static Snapshot slots[2]={{SW_DEFAULTS,0},{SW_DEFAULTS,0}};
#endif
static volatile uint32_t current, sounding;
static SwVoice voice=SW_INIT;
static uint32_t panic_seen;
#ifdef SWARA_F03
#include "classic_audio.h"
#endif
static void publish(void) {
    uint32_t next=current^1u;
    slots[next].patch=mono.patch;
    slots[next].panic=mono.panic;
#ifdef SWARA_F02
#ifdef SWARA_F03
    // Foreground only. Neither initial snapshot can enable Classic.
    static uint8_t prepared;
    if(!prepared){classic_prepare();prepared=1;}
    slots[next].filter=filter_patch;
#endif
#ifdef SWARA_F04
    ModPatch *m=&pair.motion;
#ifdef SWARA_F05
    publish_score(next);
#ifdef SWARA_F07
    scores[next].channel=midi_out_ch();
#endif
    slots[next].manual=record_mode==1;
    m->length=pattern.length;
    for(int j=0;j<16;++j)m->lane[j]=pattern.cell[j].cc;
#endif
    m->routed=mod_routing(m);
    m->cut=filter_patch.cut;
    m->res=filter_patch.res;
    m->wheel=(uint8_t)(midi_mod*2);
    m->bend=(uint8_t)((midi_bend+8192)>>6);
    uint32_t tempo=clk_ext()?clock_bpm10():clk_tempo*10u;
#ifdef SWARA_F08
    m->fx_tempo=tempo<400?40:tempo>2400?240:(tempo+5)/10;
#endif
    for(int i=0;i<2;++i)m->increment[i]=mod_increment(&m->lfo[i],tempo);
#endif
    slots[next].pair=pair;
    slots[next].pair.bass=mono.count>1?mono.order[0]:0;
#endif
    __asm__ volatile("" ::: "memory");
    current=next;
#ifdef SWARA_F05
    // A key-start interrupt must see the note that requested playback.
    key_transport();
#endif
}
static int quiet(void) { return !mono.patch.gate && !sounding; }

#ifdef SWARA_F05
#include "score_audio.h"
#endif
static void app_audio(int32_t *out,uint32_t n) {
    uint32_t index=current;
    __asm__ volatile("" ::: "memory");
    const Snapshot *s=&slots[index];
#ifdef SWARA_F03
    uint32_t started=trial_ticks();
    profile_fir=profile_circuit=0;
    int change=s->filter.on!=classic_running;
#ifdef SWARA_F08
    // Returning to Dry clears a Classic trip. A Dry FX trip requires
    // bypassing the slot and releasing the keys.
    int recover=filter_trip && !classic_running && !s->pair.motion.fx.on && !s->patch.gate && !clk_run;
    if(recover || change || panic_seen!=s->panic){
        fx_restart(&s->pair.motion,!change && !recover);
#else
    if(change || panic_seen!=s->panic){
#endif
        classic_start(s->filter.on);
#else
    if(panic_seen!=s->panic){
#endif
        panic_seen=s->panic;
        voice=(SwVoice)SW_INIT;
#ifdef SWARA_F02
        dual_reset();
        engine_audio=(DualAudio)DUAL_AUDIO_INIT;
#endif
        click_left=0;
    }
#ifdef SWARA_F05
    if(change)tail_pending=0;
#endif
    clock_audio(n);
#ifdef SWARA_F05
    const Performance *score=&scores[index];
    s=score_begin(s,score);
#endif
    vib_ph+=137130000u;
#ifdef SWARA_F04
    // Avoid doubling the direct controls when a patch takes ownership.
    const ModPatch *m=&s->pair.motion;
    int32_t pitch=bend_q12();
    if(m->routed&ROUTED_BEND)pitch=0;
    if(!(m->routed&ROUTED_WHEEL))pitch+=(aux_sine(vib_ph)*(int32_t)(m->wheel>>1))>>11;
#else
    int32_t pitch=bend_q12()+((aux_sine(vib_ph)*(int32_t)midi_mod)>>11);
#endif
    int32_t bend=pitch/32;
    int32_t volume=midi_vol_q15();
    for(uint32_t i=0;i<n;++i) {
#ifdef SWARA_F03
#ifdef SWARA_F05
        if(was_playing){
            if(!player.left)play_pulse(score);
            --player.left;
        }
#endif
        int32_t x=trial_sample(s,bend,i,started,out)*volume/32768;
#elif defined(SWARA_F02)
        int32_t x=dual_frame(&voice,&s->patch,&s->pair,bend,&engine_audio)*volume/32768;
#else
        int32_t x=sw_frame(&voice,&s->patch,bend)*volume/32768;
#endif
        if(click_left){
            if(click_wait) --click_wait;
            else{
                click_ph+=click_inc;
                x+=aux_sine(click_ph)*(int32_t)click_left/1060;
                --click_left;
            }
        }
        out[i*2]+=x;
        out[i*2+1]+=x;
    }
    sounding=voice.stage!=SW_DEAD || voice.prev || voice.now;
}
#include "smoke.h"
