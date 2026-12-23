/* SPDX-License-Identifier: GPL-3.0-only
 * SWARA FM F01-D. Copyright 2026 MontroneDSP.
 * Board, clock, beat click and vibrato adapted from zvenson's Dinghy v0.6.1.
 * See LICENSE_PROVENANCE.md. F02 selects the SWARA dual generator. */
#define SWARA_F01_D 1
#ifdef SWARA_F02
#ifdef SWARA_F03
#ifdef SWARA_F07
#ifdef SWARA_F12_RC
#define APP_NAME "SWARA XT FM-1"
#ifndef APP_VER
#define APP_VER "1.0.0-rc.5"
#endif
#else
#define APP_NAME "SWARA XT  /  FM-1"
#endif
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
#ifdef SWARA_F05
static volatile uint32_t trs_lost;
static void clock_input(uint32_t st,uint32_t source);
#ifdef SWARA_F12_RC
// Real-time bytes bypass the voice queue, including when Internal ignores
// external tempo. Track traffic separately from transport ownership.
static volatile uint32_t midi_activity;
#define STORAGE_RX() (midi_activity=fm1_ms)
#define MIDI_RT_PORT(st,src) do { STORAGE_RX();clock_input(st,src); } while(0)
#else
#define MIDI_RT_PORT(st,src) clock_input(st,src)
#endif
#endif
static volatile uint32_t peak_ticks, missed;
#ifdef SWARA_SCHED_TRACE
#include "schedule_trace.h"
#else
#define SCHED_STAGE(x) ((void)0)
#endif
#ifdef SWARA_SCHED_SERVICE
static void display_yield(void);
#endif
#ifdef SWARA_SCHED_RETRY
static void retry_settle(void);
static unsigned normal_retry;
#endif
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
#ifdef SWARA_F12
#include "program_change.h"
#endif
#ifdef SWARA_F12_RC
static volatile uint32_t silent_blocks;
#define MIDI_ACTIVITY() (midi_activity=fm1_ms)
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
static volatile uint32_t panic_seen;
#ifdef SWARA_F03
#include "classic_audio.h"
#ifdef SWARA_F09
#include "clouds_audio.h"
// Freeze only the published audio snapshot. The saved patch remains
// untouched. Never start or keep a pause through a new performance.
static uint8_t save_pause;
enum { SAVE_READY, SAVE_LIMIT, SAVE_STOP, SAVE_CLOCK, SAVE_PEDAL,
       SAVE_KEYS, SAVE_MIDI, SAVE_LOOP, SAVE_TAIL, SAVE_PREPARE,
       SAVE_PAUSING, SAVE_SETTLE, SAVE_USB, SAVE_STORAGE };
#ifdef SWARA_F12_RC
#ifdef DINGHY_HOST
static unsigned test_usb_active,test_flash_off;
#endif
static unsigned storage_device(void){
#ifdef DINGHY_HOST
    if(test_usb_active)return SAVE_USB;
    if(test_flash_off)return SAVE_STORAGE;
#else
#if FELUCCA_UAC
    // Reject even before the first packet, and across host packet gaps.
    if(uac.alt)return SAVE_USB;
#endif
    if(!flash_ok)return SAVE_STORAGE;
#endif
    return SAVE_READY;
}
#endif
static unsigned save_inputs(void){
    if(filter_trip || cloud_trip)return SAVE_LIMIT;
    if(clk_run || clk_req || clk_ext_lock)return SAVE_STOP;
    if(clk_ext() || clk_source)return SAVE_CLOCK;
    if(midi_sustain)return SAVE_PEDAL;
#ifdef SWARA_F12
    if(pc_pending)return SAVE_MIDI;
#endif
    if(mono.patch.gate || mono.count || fm1_in.notes || any_midi())return SAVE_KEYS;
#ifdef DINGHY_HOST
    if(mq_r!=mq_w)return SAVE_MIDI;
#else
    if(mi_r!=mi_w)return SAVE_MIDI;
#endif
    if(loop_status==LOOP_HELD || loop_status==LOOP_PLAYING || loop_status==LOOP_WRITING)return SAVE_LOOP;
    return SAVE_READY;
}
#endif
#endif
static void publish(void) {
    uint32_t next=current^1u;
    slots[next].patch=mono.patch;
    slots[next].panic=mono.panic;
#ifdef SWARA_F09
    space_slots[next]=space;
#ifndef SWARA_F12_LIVE
    fine_slots[next]=fine_select;
#elif defined(SWARA_F12_MODES)
    delay_slots[next]=delay_legacy && delay_program(pair.motion.fx.program);
#endif
#endif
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
#ifdef SWARA_F09
    if(save_pause && save_inputs())save_pause=0;
    if(save_pause){
        slots[next].filter.on=0;
        slots[next].pair.motion.fx.on=0;
        space_slots[next].on=0;
    }
#endif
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
#ifdef SWARA_F09
    CloudPatch spatial=space_slots[index];
#ifndef SWARA_F12_LIVE
    fine_request=fine_slots[index];
#elif defined(SWARA_F12_MODES)
    delay_request=delay_slots[index];
#endif
    int send=n==CLOUD_FRAMES && cloud_admit(spatial,panic_seen!=s->panic);
    int16_t *cloud_send=cloud_input[cloud_posted&1u];
#endif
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
    uint32_t block_frame=clk_frames-n;
    if(was_playing && clk_ext_lock)player.left=external_wait(block_frame);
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
            if(!player.left)play_pulse(score,block_frame+i);
            --player.left;
        }
#endif
#ifdef SWARA_F09
        int32_t x=fm_trunc(trial_sample(s,bend,i,started,out)*volume,15);
#else
        int32_t x=trial_sample(s,bend,i,started,out)*volume/32768;
#endif
#elif defined(SWARA_F02)
        int32_t x=dual_frame(&voice,&s->patch,&s->pair,bend,&engine_audio)*volume/32768;
#else
        int32_t x=sw_frame(&voice,&s->patch,bend)*volume/32768;
#endif
#ifdef SWARA_F09
        if(send)cloud_send[i]=(int16_t)x;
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
#ifdef SWARA_F09
    if(filter_trip)cloud_cancel();
    else if(send)cloud_render(out,spatial,started);
#endif
    sounding=voice.stage!=SW_DEAD || voice.prev || voice.now;
#ifdef SWARA_F12_RC
    // fx_busy can stay armed through gaps between repeats and Clouds runs
    // even on zero input. Require actual stereo silence before idle writes.
    if(sounding || clk_run || n!=HALF_FRAMES)silent_blocks=0;
    else{
        unsigned i=0;
        while(i<2*HALF_FRAMES && !out[i])++i;
        if(i<2*HALF_FRAMES)silent_blocks=0;
        else if(silent_blocks<440u)++silent_blocks;
    }
#endif
}
#include "smoke.h"
