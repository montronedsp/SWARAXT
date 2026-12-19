/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
static Snapshot generated;
static uint8_t was_playing,tail_pending;
static uint8_t arping;
static Pattern grid;
static Groove grid_clock;

#ifdef SWARA_F07
static uint8_t stepping;
static TargetPitch selected;
// Single-core ISR publishes one complete request. Foreground owns USB admission,
// remembers the original channel and retries releases before another attack.
static volatile uint32_t seq_request;
static uint32_t seq_owned;
static int send_packet(unsigned st,unsigned n,unsigned v){
#ifndef DINGHY_HOST
    if(!usb.config || mo_w-mo_r>=MQ)return 0;
#endif
    midi_send(st,n,v);
    return 1;
}
static void seq_output(void){
    uint32_t wanted=send_sequence && !filter_trip?seq_request:0;
    if(seq_owned==wanted)return;
    if(seq_owned){
        if(!send_packet(0x80|((seq_owned>>14)&15),(seq_owned>>7)&127,0))return;
        seq_owned=0;
    }
    if(wanted && wanted==seq_request &&
       send_packet(0x90|((wanted>>14)&15),(wanted>>7)&127,wanted&127))seq_owned=wanted;
}
#endif
static inline int pitched_step(void){
#ifdef SWARA_F07
    return player.note || selected.word;
#else
    return player.note;
#endif
}
static void apply_player(void){
    SwControls *c=&generated.patch;
    const Pattern *p=&grid;
#ifdef SWARA_F07
    if(!stepping)
#endif
    {
#ifdef SWARA_F07
        generated.pair.motion.pitchWord=selected.word;
#endif
        c->gate=player.active && pitched_step();
        if(pitched_step()){c->note=player.note;c->velocity=player.velocity;}
        c->strike=player.strike;
        generated.pair.bass=player.bass;
    }
    if(player.head<16){
        unsigned i=player.head;
        generated.pair.mask=p->cell[i].cc;
        ModPatch *m=&generated.pair.motion;
        m->seq1=p->cell[i&7].cc*16;
        m->seq2=p->cell[(i&7)+8].cc*16;
        m->hit=player.hit?255:0;
    }
}
// Incoming clock is authoritative. Schedule the same rational groove in
// 1/1024 pulse units. An integral position waits for its real F8, while a
// swung position uses the measured fraction inside that pulse. Count in
// unsigned units so both the frame counter and the timeline may wrap.
static uint32_t external_due;
static inline uint32_t external_wait(uint32_t frame){
    uint32_t count=clk_ext_cnt;
    if(!count)return external_due?HALF_FRAMES:0;
    int32_t delta=(int32_t)(external_due-((count-1u)<<10));
    if(delta>=1024)return HALF_FRAMES;
    if(delta<=0)return 0;
    uint32_t offset=((uint32_t)delta*clk_q+12288u)/24576u;
    uint32_t elapsed=frame-clk_pulse_frame;
    return elapsed>=offset?0:offset-elapsed;
}
static __attribute__((noinline)) void play_pulse(const Performance *s,uint32_t frame){
    // Finish the old step at its original duration. Rebase the next
    // step index once, keeping the pulse deadline through edits.
    if(!player.tick || !(player.tick%grid_clock.duration)){
        if(player.tick){
            unsigned index=player.tick/grid_clock.duration;
            if(index>=s->pattern.length){index=0;player.loop=1;}
            player.tick=index*s->groove.duration;
        }
        if(s->pattern.direction!=grid.direction){
            player.direction=s->pattern.direction==1?-1:1;
            player.cursor=player.direction>0?0:(int)s->chord.count-1;
            player.octave=player.direction>0?0:s->pattern.octaves-1;
        }
        if(grid_clock.loop!=s->groove.loop || grid_clock.opening!=s->groove.opening)
            player.rem=12*(player.loop?s->groove.loop:s->groove.opening);
        grid=s->pattern;grid_clock=s->groove;
    }
    seq_pulse(&player,&grid,&s->chord,dual_random_byte(),generated.pair.op==9);
#ifdef SWARA_F07
    if(player.active && !(player.tick%grid_clock.duration) && grid.cell[player.head].event!=SEQ_REST){
        if(!stepping && !arping && s->type)selected=s->targets[player.head];
        else selected=(TargetPitch){0,player.note};
    }
    if(!s->midi || !player.active)seq_request=0;
    else if(!(player.tick%grid_clock.duration) && grid.cell[player.head].event!=SEQ_REST){
        unsigned vel=player.velocity?player.velocity:1;
        seq_request=(player.strike<<18)|((unsigned)s->channel<<14)|((unsigned)selected.midi<<7)|vel;
    }
#endif
    unsigned gap=seq_gap(&player,&grid,&grid_clock,clk_ext_lock?24576u:clk_q);
    if(clk_ext_lock){
        external_due+=gap;
        gap=external_wait(frame);
        // Space overdue pulses even for a malformed burst. A valid
        // straight 240 BPM pulse spans over 450 frames.
        if(!gap)gap=64;
    }
    player.left=gap;
    apply_player();
    playhead=player.head;
}
static const Snapshot *score_begin(const Snapshot *in,const Performance *s){
    const Pattern *p=&s->pattern;
    if(!s->groove.duration)return in;
#ifdef SWARA_F07
    if(!clk_run || !s->midi)seq_request=0;
#endif
    if(!clk_run){
        if(was_playing){
            playhead=255;
            tail_pending=1;was_playing=0;
#ifdef SWARA_F07
            if(stepping)tail_pending=0;
#endif
        }
        // Preserve the last generated pitch through release. Stop never
        // changes the physical ownership stack or restores a latched key.
        int suppress=(s->chord.arp || p->mode!=TRANSPORT_FREE) && !in->manual;
#ifdef SWARA_F07
        if(s->step)suppress=0;
#endif
        if(in->patch.gate && !suppress)tail_pending=0;
        if(tail_pending || (suppress && in->patch.gate)){
            generated=*in;
            generated.patch.gate=0;
            if(tail_pending && pitched_step()){
                generated.patch.note=player.note;generated.patch.velocity=player.velocity;
                generated.pair.bass=player.bass;
#ifdef SWARA_F07
                generated.pair.motion.pitchWord=selected.word;
#endif
            }
            return &generated;
        }
        return in;
    }
    generated=*in;
    const int transport_start=restarting;
#ifdef SWARA_F07
    if(stepping!=s->step){stepping=s->step;restarting=1;}
#endif
    if(!was_playing || restarting || arping!=s->chord.arp){
#ifdef SWARA_F07
        selected=(TargetPitch){0,0};seq_request=0;
#endif
        seq_start(&player,p,&s->chord,voice.strike);
        // Mode changes join the current pulse. A real Start always owns
        // pulse zero even when USB delivered multiple F8s in that packet.
        external_due=(!transport_start && clk_ext_lock && clk_ext_cnt)?(clk_ext_cnt-1u)<<10:0;
        arping=s->chord.arp;
        restarting=0;was_playing=1;tail_pending=0;
    }
    if(s->chord.arp && !s->chord.count)player.active=player.gate=0;
    apply_player();
    return &generated;
}
