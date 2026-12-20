/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * The board consumes original mixer bytes. Its own analog VCA replaces
 * the dry adapter's DC tracker and digital VCA while Classic is selected. */
#pragma once
#ifdef DINGHY_HOST
// Test-only clock injection. A host never supplies a hardware reading.
static uint32_t simulated_cost;
static uint32_t trial_ticks(void){return simulated_cost;}
#else
static uint32_t trial_ticks(void){return fm1_ticks();}
#endif
#define CLASSIC_TIMING 1
static uint32_t profile_fir,profile_circuit;
static volatile uint32_t trip_share; // 0..100, or 101 if the trip preceded sampling
static inline uint32_t profile_ticks(void){
    __asm__ volatile("" ::: "memory");
    uint32_t t=trial_ticks();
    __asm__ volatile("" ::: "memory");
    return t;
}
static inline void profile_record(uint32_t start,uint32_t split,uint32_t end){
    profile_fir+=split-start;
    profile_circuit+=end-split;
}
#include "classic.h"
#undef CLASSIC_TIMING
#ifdef SWARA_F08
#include "fx_audio.h"
#endif
static Classic board;
static uint8_t classic_running;
static volatile uint32_t filter_trip;
// A board can be enabled by the wheel. Only an admitted musical gate
// may start the audio path. Latch across release, pedal and retrigger.
static volatile uint32_t first_note;
static volatile uint32_t trip_note;
static BoardCv held_cv;

static BoardCv classic_cv(const FilterPatch *f,const SwControls *c,const DualPatch *p,uint8_t vca){
    // Round to the 7-bit patch grid, track, saturate, then add the
    // knob's half-semitone remainder. Duo bypasses note tracking.
    int code=(f->cut+1)>>1;
    int pitch=p->op==9?0:(int)c->note-64;
    int cutoff=2*(code+pitch);
    cutoff=cutoff<0?0:cutoff>255?255:cutoff;
    if((f->cut&1) && cutoff)--cutoff;
    BoardCv result={0};result.cutoff=cutoff;result.resonance=4*f->res;result.vca=vca;
    return result;
}
#ifdef SWARA_F06
// Match SWARA XT's post-clip adjustment. Two CV bytes per semitone,
// (2 * tracking - 1) octaves/octave. The Duo operator bypasses tracking.
static inline BoardCv tracked_cv(uint8_t cut,uint8_t res,uint8_t amp,Tone t,int word,int op){
    int offset=op==9?0:(int)t.track*(word-8192)*2;
    int q=cut*256+t.fine+(offset+(offset<0?-12:12))/25;
    q=q<0?0:q>255*256?255*256:q;
    return (BoardCv){(uint8_t)(q>>8),res,amp,(uint8_t)q};
}
static inline BoardCv adjusted_cv(uint8_t cut,uint8_t res,uint8_t amp,Tone t,int note,int op){
    return tracked_cv(cut,res,amp,t,note*128,op);
}
#endif
static int32_t classic_frame(SwVoice *v,const SwControls *c,const DualPatch *p,int bend,
                             DualAudio *audio,const FilterPatch *f){
    v->clock+=20000;
    if(v->clock>=22491){
        v->clock-=22491;
        if(!v->remaining){
            if(!first_note && c->gate)first_note=c->note;
            dual_block(v,c,p,bend,audio->block);
#ifdef SWARA_F08
            fx_boundary(&p->motion,v);
#endif
#ifdef SWARA_F04
            (void)f; // Both base controls published with the modulation patch.
#ifdef SWARA_F06
#ifdef SWARA_F07
            if(p->motion.pitchWord)
                held_cv=tracked_cv(v->mod_cut,v->mod_res,v->vca,p->motion.tone,p->motion.pitchWord,p->op);
            else
#endif
            held_cv=adjusted_cv(v->mod_cut,v->mod_res,v->vca,p->motion.tone,c->note,p->op);
#else
            held_cv=(BoardCv){v->mod_cut,v->mod_res,v->vca};
#endif
#else
            held_cv=classic_cv(f,c,p,v->vca);
#endif
        }
        int32_t x=(int32_t)audio->block[40-v->remaining]-128;
        --v->remaining;
        int32_t input=trim_sample(&audio->gain,p->trim,x)*1024;
        // Continue oscillator phase, trim ramp and the exact CV schedule
        // while armed, independently of any residual mixer bytes.
        int32_t y=0;
        if(!first_note)pristine_frame(&board,delayed_cv(&board,held_cv));
        else y=classic_process(&board,input,held_cv);
        v->prev=v->now;
#ifdef SWARA_F09
        v->now=rails(fm_trunc(y,10),20480);
#else
        v->now=rails(y/1024,20480);
#endif
#ifdef SWARA_F08
        if(fx.unit.program || fx.step)v->now=fx_native(y,v->now);
#endif
    }
#ifdef SWARA_F08
    return fx_output(sw_interpolate(v));
#else
    return sw_interpolate(v);
#endif
}
static void classic_start(int enabled){
    classic_running=enabled;
    first_note=0;
    if(!enabled)filter_trip=0;
    else {
        memset(&board,0,sizeof board);
        held_cv=(BoardCv){0};
    }
}
static int32_t trial_sample(const Snapshot *s,int bend,uint32_t index,uint32_t started,int32_t *out){
    // Preserve the actual completion timer and overrun counter. If this
    // trial consumes 4 ms before completing, stop further board work,
    // latch the failure and mute the voice until explicitly returned to Dry.
    int guarded=classic_running;
#ifdef SWARA_F08
    guarded=guarded || fx.unit.program || s->pair.motion.fx.on;
#endif
    if(guarded && !filter_trip && (index&7u)==0 && trial_ticks()-started>=96000u){
        uint32_t total=profile_fir+profile_circuit;
        trip_share=total && total<=139320u?(100u*profile_fir+total/2)/total:101;
        // One-based so a trip before frame zero is still latched.
        trip_note=first_note;
        filter_trip=index+1;
#ifdef SWARA_SCHED_TRACE
        trace_issue(LIMIT_CLASSIC,0,trial_ticks()-started);
#endif
        // Already rendered samples are still private to this half buffer.
        unsigned length=index<32?index:32;
        for(unsigned n=0;n<length;++n){
            unsigned j=2*(index-1-n);
            out[j]=out[j+1]=out[j]*(int32_t)n/(int32_t)length;
        }
    }
    if(classic_running && !filter_trip)
        return classic_frame(&voice,&s->patch,&s->pair,bend,&engine_audio,&s->filter);
#ifdef SWARA_F08
    if(!filter_trip){
        voice.clock+=20000;
        if(voice.clock>=22491){
            voice.clock-=22491;
            if(!voice.remaining){
                dual_block(&voice,&s->patch,&s->pair,bend,engine_audio.block);
                fx_boundary(&s->pair.motion,&voice);
            }
            int raw=(int)engine_audio.block[40-voice.remaining--]-128;
            int dry=sw_gain(&voice,trim_sample(&engine_audio.gain,s->pair.trim,raw));
            voice.prev=voice.now;
            voice.now=fx_native(dry*1024,dry);
        }
        return fx_output(sw_interpolate(&voice));
    }
#endif
    int32_t x=dual_frame(&voice,&s->patch,&s->pair,bend,&engine_audio);
    return filter_trip?0:x;
}
