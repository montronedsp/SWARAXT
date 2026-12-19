// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include "Engine/GrooveClock.h"
#include "avrlib/random.h"
#include "shruthi/audio_out.h"
#include "shruthi/midi_dispatcher.h"
#include "shruthi/part.h"
#include "shruthi/resources.h"
#include "shruthi/storage.h"
#include "sequence.h"

struct Tap {
    int note=-1,velocity=0,ons=0;
    static void on(void *user,uint8_t n,uint8_t v,uint8_t) noexcept {
        auto& self=*static_cast<Tap*>(user);
        self.note=n;self.velocity=v;self.ons++;
    }
    static void off(void *user,uint8_t n) noexcept {
        auto& self=*static_cast<Tap*>(user);
        if(n==self.note)self.note=-1;
    }
};
static void timing(){
    unsigned count=0;
    for(int length=1;length<=16;length++)for(int division=0;division<12;division++)
    for(int feelId=0;feelId<6;feelId++)for(int amount:{0,1,63,127}){
        Pattern p=INIT_PATTERN;
        p.length=length;p.division=division;p.groove=feelId;p.swing=amount;
        Groove g;groove_config(&g,&p);
        swaraxt::groove::HostTimeline host;
        host.configure(length,pulses[division],feelId,amount);
        for(unsigned quarter:{11040u,22050u,66144u}){
            unsigned frames=0;Player s{};
            for(unsigned k=0;k<g.period*3+1;++k){
                double expected=host.tickPpq(k)*quarter;
                assert(std::abs(expected-frames)<=0.500001);
                unsigned gap=seq_gap(&s,&p,&g,quarter);
                assert(gap>256);
                frames+=gap;count++;
            }
        }
    }
    std::printf("PASS %u pulse positions within half a frame of GrooveClock::HostTimeline\n",count);
}
static unsigned count=0;
static void reference(int arp,int dir,int oct,int pattern,int division,int n){
    shruthi::HostAudioRing ring;
    avrlib::Random random;
    shruthi::MidiDispatcher midi;
    shruthi::Storage storage;
    shruthi::Part part;
    ring.Init();random.Seed(0x1234);part.Init(ring,random,midi,storage);
    Tap tap;
    auto& q=*part.mutable_sequencer_settings();
    q.seq_tempo=0;q.seq_mode=arp?shruthi::SEQUENCER_MODE_ARP:shruthi::SEQUENCER_MODE_SEQ;
    q.arp_direction=dir;q.arp_range=oct;q.arp_pattern=pattern;q.arp_clock_division=division;
    Pattern p=INIT_PATTERN;
    q.pattern_rotation=p.rotation=(n+dir)&15;
    q.pattern_size=p.length=1+(division*7+pattern+dir)%16;
    p.direction=dir;p.octaves=oct;p.rhythm=pattern;p.division=division;p.mode=TRANSPORT_NOTE;
    p.gate=5+(dir*19+oct*15)%96;
    part.SetGatePercent(p.gate);
    for(int j=0;j<16;++j){
        auto& cell=p.cell[j];
        cell.note=45+j;cell.event=(j%5==1?SEQ_REST:SEQ_NOTE);
        q.steps[j].set_raw(cell.note|(cell.event==SEQ_NOTE?128:0),cell.velocity|cell.cc);
    }
    Chord chord{};chord.arp=arp;chord.count=n;
    int notes[]={66,48,57,78,50,59,61,83};
    for(int j=0;j<n;j++){
        chord.key[j]={uint8_t(notes[j]),uint8_t(100-j)};
        part.NoteOn(0,notes[j],100-j);
    }
    if(arp && dir!=4)std::sort(chord.key,chord.key+n,[](ChordKey a,ChordKey b){return a.note<b.note;});
    midi.setSequencerNoteTap({Tap::on,Tap::off,&tap});
    part.Start(false);
    Player s;seq_start(&s,&p,&chord,0);
    Groove g;groove_config(&g,&p);
    for(unsigned k=0;k<g.period*2+1;k++){
        unsigned r=random.state_msb();
        part.Clock(false);
        seq_pulse(&s,&p,&chord,r,0);
        if(s.head!=part.playback_step() || s.gate!=part.gate_counter_for_tests() ||
           (s.active?s.note:-1)!=tap.note || s.strike!=(unsigned)tap.ons || (s.active && s.velocity!=tap.velocity)){
            std::fprintf(stderr,"arp%d dir%d oct%d pat%d div%d n%d pulse%u FM %d/%d/%d/%u desktop %d/%d/%d/%d\n",
                arp,dir,oct,pattern,division,n,k,s.active?s.note:-1,s.velocity,s.gate,s.strike,
                tap.note,tap.velocity,part.gate_counter_for_tests(),tap.ons);
            std::abort();
        }
        assert(part.modulation_source(0,shruthi::MOD_SRC_SEQ)==p.cell[s.head].cc*16);
        assert(part.modulation_source(0,shruthi::MOD_SRC_SEQ_1)==p.cell[s.head&7].cc*16);
        assert(part.modulation_source(0,shruthi::MOD_SRC_SEQ_2)==p.cell[(s.head&7)+8].cc*16);
        assert(part.modulation_source(0,shruthi::MOD_SRC_STEP)==s.hit*255);
        seq_gap(&s,&p,&g,22050);count++;
    }
}
int main(){
    timing();
    for(int dir=0;dir<5;dir++)for(int oct=1;oct<=4;oct++)for(int mask=0;mask<=15;mask++)
        for(int n:{1,3,8})reference(1,dir,oct,mask,(oct+mask+n)%12,n);
    for(int div=0;div<12;div++)for(int pattern=0;pattern<16;pattern++)
        reference(0,0,1,pattern,div,3);
    std::printf("PASS %u pulses vs real SWARA Part, 960 arp and 192 melodic cases including gate, notes, velocity, controller and step\n",count);
}
