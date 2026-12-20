/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * One foreground publisher. Only the ISR advances transport and generated notes. */
#pragma once
#include "sequence.h"
#ifdef SWARA_F07
#include "performance.h"
static PitchLane live_pitch,undo_pitch;
static uint8_t step_only,seq_lock=1,send_sequence;
#ifdef SWARA_F12
static uint8_t fx_lock;
static int sequence_busy(void){
    return clk_run || clk_req || clk_ext_lock || clk_ext() || clk_source || mono.count || fm1_in.notes;
}
#endif
static int pitch_transpose;
#ifdef SWARA_F11
static void factory_boot(void);
#endif
static void instrument_boot(void){
#if defined(DINGHY_HOST) && defined(FM_MATCH_F06)
    // A separate regression executable starts at the old Dry + Free settings.
    filter_patch.on=0;step_only=0;
#else
    // PLAY must generate the programmed melody after a cold start (F06 behavior).
    filter_patch.on=1;step_only=0;
#ifdef SWARA_F11
    factory_boot();
#endif
#endif
}
#else
#define step_only 0
#endif
typedef struct {
    Pattern pattern; Groove groove; Chord chord;
#ifdef SWARA_F07
    TargetPitch targets[16];
    uint8_t step,type,midi,channel;
#endif
} Performance;
static Pattern pattern=INIT_PATTERN,undo_pattern;
static uint8_t step_cursor,arp_enabled,record_mode,step_keys,undo_valid;
static uint8_t sound_dirty,pattern_dirty,new_press;
static uint32_t last_entry;
static uint32_t panel_revision;
static volatile uint32_t playhead=255;
static Performance scores[2];
static Player player;

#ifdef SWARA_F07
static PitchLane lane_state(void){
    PitchLane lane=live_pitch;
    lane.play=step_only?0:arp_enabled?1:2;
    return lane;
}
static void restore_lane(PitchLane lane){
    live_pitch=lane;step_only=lane.play==0;arp_enabled=lane.play==1;
}
#endif
static void remember_pattern(void){
#ifdef SWARA_F07
    undo_pitch=lane_state();
#endif
    undo_pattern=pattern;
    undo_valid=1;
}
static void entered_note(uint32_t note,uint32_t velocity){
    // Mono priority also increments the voice strike when a release
    // restores an older key. Only an actual press may start a stopped clock.
    new_press=1;
    if(!record_mode)return;
    unsigned n=record_mode==1?step_cursor:playhead;
    if(n>=16 || (record_mode==2 && !clk_run))return;
    remember_pattern();last_entry=fm1_ms;
    Cell *a=&pattern.cell[n];
#ifdef SWARA_F07
    if(live_pitch.type&1)live_pitch.cv[n]=note*1024;
    else if(live_pitch.type==SCALE_PITCH)live_pitch.degree[n]=mapped_degrees[note];
    else
#endif
    a->note=note;
    a->event=SEQ_NOTE;
    a->velocity=velocity&112;
    if(record_mode==1)step_cursor=(n+1)&15;
    pattern_dirty=1;++panel_revision;
}
static void key_transport(void){
    static uint8_t key_start;
    const int held=mono.count>0;
    int changed=new_press;new_press=0;
    if(clk_ext_lock || clk_req==2 || (!clk_run && !clk_req))key_start=0;
    // Timing clock alone supplies tempo, not ownership of key transport.
    if(!clk_ext_lock && !clk_req && record_mode!=1){
        if(!clk_run && held && changed && (step_only || arp_enabled || pattern.mode!=TRANSPORT_FREE)){
            key_start=1;clock_start();
        }else if(key_start && !held && (step_only || arp_enabled || pattern.mode==TRANSPORT_NOTE)){
            key_start=0;clock_stop();
        }
    }
}
static void publish_score(unsigned next){
    Performance *s=&scores[next];
    s->pattern=pattern;
#ifdef SWARA_F07
    s->step=step_only;
    s->type=live_pitch.type;
    s->midi=send_sequence && !arp_enabled && !step_only &&
        (!s->type || s->type==QUANT_PITCH);
    if(!step_only && !arp_enabled && live_pitch.type){
        int held=pattern.mode!=TRANSPORT_FREE && mono.count?mono.order[mono.count-1]:0;
        if(!clk_run || pattern.mode==TRANSPORT_FREE)pitch_transpose=0;
        if(held)pitch_transpose=held-60;
        for(int j=0;j<16;j++)s->targets[j]=resolve_pitch(&live_pitch,j,pitch_transpose,held);
    }
#endif
    groove_config(&s->groove,&pattern);
    Chord *ch=&s->chord;
    ch->arp=arp_enabled;ch->count=mono.count<8?mono.count:8;
    for(unsigned i=0;i<ch->count;i++){
        unsigned n=mono.order[mono.count-ch->count+i],j=i;
        if(ch->arp && pattern.direction!=4)
            while(j && ch->key[j-1].note>n){ch->key[j]=ch->key[j-1];--j;}
        ch->key[j]=(ChordKey){n,mono.velocity[n]};
    }
}
static int select_white(unsigned k){
    static const uint8_t white[]={0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
    if(!step_keys)return 0;
    for(unsigned n=0;n<16;n++)if(k==white[n]){step_cursor=n;++panel_revision;break;}
    return 1; // black keys also stay silent and acquire no release ownership
}
