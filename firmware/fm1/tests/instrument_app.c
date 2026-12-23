// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#define main simulator_main
#include "swara.c"
#include "filter_control.h"
#undef main
#include <assert.h>
#include "board_modes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void turn(int k,int d){host_enc[k]=d;controls(0);}
static void press(unsigned k){controls(1u<<k);}
static unsigned peak;
static void block(void){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);seq_output();fm1_ms+=6;
    for(int j=0;j<512;j+=2){
        assert(pcm[j]==pcm[j+1] && abs(pcm[j])<29491);
        if(peak<(unsigned)abs(pcm[j]))peak=abs(pcm[j]);
    }
    assert(!filter_trip);
}
static void drain(void){
    for(int i=0;i<430;i++)block();
    assert(!clk_run && quiet());
}
static void boot_controls(void){
    apply();instrument_boot();scan_library();block();
    assert(classic_running && !first_note && !step_only && !arp_enabled && !send_sequence);
    assert(pattern.mode==TRANSPORT_FREE);
    assert(cfg.tempo==120 && pattern.division==7 && pattern.gate==50 && !pattern.swing);
    assert(!pattern.direction && pattern.octaves==1 && pattern.rhythm==1 && seq_lock);
#ifdef SWARA_F11
    Sound boot;
    capture(&boot,&mono.patch,&pair,&filter_patch,patch_name);
    assert(browse[0]==12 && loaded_program==12 && !strcmp(boot.name.text,"FLO BASS"));
    assert(!memcmp(&boot,&programs[11].sound,sizeof boot) && !sound_dirty && !pattern_dirty);
    assert(!memcmp(&pair.motion.tone,&programs[11].tone,sizeof(Tone)));
    assert(!pair.motion.fx.on && !space.on && !TEST_FINE_SELECTED);
    // Keep the 430-block release regression on its original INIT patch.
    // The full Flo bass tail is tested separately in schedule_app.c.
    turn(ENC_PRESETS,FACTORY_COUNT-1);assert(browse[0]==0);press(BTN_SEL);
    assert(!loaded_program && !strcmp(patch_name.text,"INIT") && filter_patch.on);
#endif
    unsigned t=mono.patch.timbre;
    turn(ENC_KNOB4,20);assert(pair.motion.depth_lfo==20 && !dirty && !cfg.click && t==mono.patch.timbre);
    play(53,110);block();
    assert(!splash_draw(1) && !clk_run && first_note==53 && voice.gate);
    page_to(MODE_PAGE);turn(MODE_ENCODER,-1);assert(status==9 && filter_patch.on);
    for(int j=0;j<120;j++){block();assert(!clk_run && voice.gate);}
    stop(53);drain();
    // Regression: a cold boot followed by PLAY with no keys held used
    // to advance the F07 playhead while producing no melody whatsoever.
    peak=0;press(BTN_PLAY);block();
    assert(clk_run && playhead==0 && player.note==48 && generated.patch.gate);
    unsigned visited=0;
    for(int j=0;j<400;j++){
        block();assert(playhead<16 && !mono.count && !seq_owned);
        if(generated.patch.gate){
            assert(generated.patch.note==pattern.cell[playhead].note);
            visited|=1u<<playhead;
        }
    }
    assert(peak>500 && (visited&1) && (visited&4) && (visited&16));
    press(BTN_PLAY);block();drain();
    puts("PASS actual Classic startup, manual PLAY melody without held notes, progression, gate, stop and silent tail");
    // Explicit Step remains a keyboard modulation mode.
    page_to(PLAYMODE);turn(ENC_KNOB1,-2);assert(step_only);
    play(53,110);block();
    assert(clk_run && playhead==0 && generated.patch.note==53 && generated.patch.gate);
    for(int j=0;j<120;j++){block();assert(generated.patch.note==53 && generated.patch.gate);}
    assert(generated.pair.mask==pattern.cell[playhead].cc);
    stop(53);drain();
    page_to(MODE_PAGE);
    turn(MODE_ENCODER,-1);block();assert(!filter_patch.on && !classic_running);
    press(BTN_HOME);turn(ENC_KNOB4,127);
#ifdef SWARA_F12_RC
    assert(pair.motion.depth_lfo==63 && dirty && !filter_patch.on && mono.patch.timbre==t);
#else
    assert(pair.motion.depth_lfo==63 && !dirty && mono.patch.timbre==t);
#endif
    turn(ENC_KNOB4,-127);turn(ENC_SELECT,1);
    assert(!filter_patch.on && !pair.motion.depth_lfo && cfg.tempo==121);
    turn(ENC_SELECT,-1);page_to(MODE_PAGE);turn(MODE_ENCODER,1);block();assert(classic_running);
    puts("PASS filter-only bypass, HOME LFO2 in both states, immediate skip, Step modulation with held N53 and silent stop");
}
static void randomize_round_trip(void){
    turn(ENC_KNOB2,-127);turn(ENC_KNOB3,127);
    assert(random_low==-48 && random_high==48);
    Pattern before=pattern;
    press(BTN_SEL);Pattern after=pattern;
    assert(memcmp(&before,&after,sizeof before) && pattern_dirty);
    turn(ENC_KNOB4,-1);assert(!memcmp(&before,&pattern,sizeof before));
    turn(ENC_KNOB4,1);assert(!memcmp(&after,&pattern,sizeof after));
    turn(ENC_KNOB4,-1);
}
static void edits(void){
#ifdef SWARA_F12_RC
    press(BTN_HOME);press(BTN_SEQ);assert(nav.page==RANDOMIZE);
    turn(ENC_ALGORITHM,-1);assert(nav.page==ROUTING);
    turn(ENC_ALGORITHM,1);assert(nav.page==RANDOMIZE);
    randomize_round_trip();
    press(BTN_HOME);press(BTN_REC);assert(nav.page==STEPS && !record_mode);
    press(BTN_HOME);press(BTN_SEQ);assert(nav.page==RANDOMIZE);
#endif
    press(BTN_SEQ);assert(nav.page==STEPS);
    turn(ENC_KNOB2,-1);assert(pattern.cell[0].event==SEQ_REST);
    turn(ENC_KNOB2,1);assert(pattern.cell[0].event==SEQ_NOTE);
    press(BTN_SEQ);assert(nav.page==CLOCK);
    press(BTN_SEQ);assert(nav.page==PLAYMODE);
    turn(ENC_KNOB1,1);assert(arp_enabled && !step_only);
    turn(ENC_KNOB1,1);assert(!arp_enabled && !step_only && pattern.mode==TRANSPORT_FREE);
#ifndef SWARA_F12_RC
    press(BTN_SEQ);assert(nav.page==RANDOMIZE);
    randomize_round_trip();
#endif
    press(BTN_SEQ);assert(nav.page==PITCHPAGE);
    turn(ENC_KNOB1,1);turn(ENC_KNOB4,1);
    assert(live_pitch.cv[0]==49*1024 && pattern.cell[0].note==48);
    page_to(STEPS);turn(ENC_KNOB1,1);assert(live_pitch.cv[0]==49*1024+10);
    page_to(PITCHPAGE);turn(ENC_KNOB1,1);turn(ENC_KNOB4,-5);
    assert(live_pitch.degree[0]==-5);
    turn(ENC_KNOB1,1);assert(live_pitch.cv[0]==49*1024+10 && live_pitch.degree[0]==-5);
    turn(ENC_KNOB2,1);
    press(BTN_SEQ);assert(nav.page==ROUTING);
    turn(ENC_KNOB3,1);assert(send_sequence);
    turn(ENC_KNOB4,1);assert(pattern.mode==TRANSPORT_NOTE);
    press(BTN_SEQ);assert(nav.page==SEQ_FIRST);
    puts("PASS six pages, step event order, independent pitch lanes, range bounds and reversible randomization");
}
#ifdef SWARA_F12_RC
static void page_lights(void){
    const unsigned pages_mask=(1u<<BTN_HOME)|(1u<<BTN_EDIT)|(1u<<BTN_ENV)|(1u<<BTN_LFO)|
        (1u<<BTN_ARP)|(1u<<BTN_SEQ)|(1u<<BTN_GLO)|(1u<<BTN_FX)|(1u<<BTN_SAVE);
    navigation_backlight();
    assert(host_glow==pages_mask);
    const int page_list[]={HOME,MIX,OSC2,ENV1,ENV2,LFO2,TIMING,ARP,RANDOMIZE,STEPS,G_CLOCK,FX,SAVE,LOAD};
    const int light_list[]={BTN_HOME,BTN_EDIT,BTN_EDIT,BTN_ENV,BTN_ENV,BTN_LFO,BTN_LFO,
                            BTN_ARP,BTN_SEQ,BTN_SEQ,BTN_GLO,BTN_FX,BTN_SAVE,-1};
    arp_enabled=0;pair.motion.fx.on=0;space.on=0;
    for(unsigned i=0;i<sizeof page_list/sizeof *page_list;i++){
        page_to(page_list[i]);navigation_lights();
        assert((host_leds&pages_mask)==(light_list[i]<0?0:1u<<light_list[i]));
        assert(host_glow==pages_mask);
    }
    page_to(HOME);arp_enabled=1;space.on=1;navigation_lights();
    assert((host_leds&pages_mask)==((1u<<BTN_HOME)|(1u<<BTN_ARP)|(1u<<BTN_FX)));
    space.on=0;pair.motion.fx.on=1;navigation_lights();
    assert(host_leds&(1u<<BTN_FX));
    filter_trip=1;navigation_lights();
    assert(!(host_leds&(1u<<BTN_FX)));
    filter_trip=0;pair.motion.fx.on=0;arp_enabled=0;navigation_lights();
    assert((host_leds&pages_mask)==(1u<<BTN_HOME));
    puts("PASS dim navigation buttons, bright page family, and FX/ARP status");
}
#endif
static void routes(void){
    for(unsigned type=0;type<4;type++){
        choose_pitch(&live_pitch,&pattern,type);
        midi_ch=6;
        play(62,90);block();
        assert(clk_run && playhead==0 && generated.patch.note==50 && generated.patch.gate);
        int should=type==MIDI_PITCH || type==QUANT_PITCH;
        assert(!!seq_owned==should);
        if(type){
            TargetPitch expected=resolve_pitch(&live_pitch,0,2,62);
            assert(generated.pair.motion.pitchWord==expected.word);
            if(should)assert(((seq_owned>>7)&127)==expected.midi);
        }else assert(!generated.pair.motion.pitchWord && ((seq_owned>>7)&127)==50);
        if(should)assert(((seq_owned>>14)&15)==5);
        midi_ch=1;stop(62);block();assert(!seq_owned && !clk_run && !generated.patch.gate);
    }
    page_to(ROUTING);turn(ENC_KNOB3,-1);play(63,80);block();assert(!seq_owned);
    stop(63);drain();
#ifdef SWARA_F12
    press(BTN_GLO);turn(ENC_KNOB3,-1);assert(!seq_lock);
#else
    turn(ENC_KNOB2,-1);assert(!seq_lock);
#endif
    press(BTN_HOME);
#ifdef SWARA_F11
    turn(ENC_PRESETS,-3); // INIT back to the same companion program.
#else
    turn(ENC_PRESETS,55);
#endif
    press(BTN_SEL);assert(nav.page==DISCARD);
    press(BTN_SEL);assert(arp_enabled && pattern.octaves==2 && pattern.direction==1 && loaded_program==9);
    assert(!pattern_dirty && !live_pitch.ready && !live_pitch.type && !undo_valid);
    // Arp exit restores melodic playback, and INIT recall enables Free Seq.
    page_to(ARP);press(BTN_SEL);assert(!arp_enabled && !step_only);
    kind=1;browse[1]=0;page_to(LOAD);pattern_dirty=0;press(BTN_SEL);
    assert(!step_only && !arp_enabled && pattern.mode==TRANSPORT_FREE);
    press(BTN_PLAY);block();assert(generated.patch.gate && player.note==48);
    press(BTN_PLAY);block();drain();
    puts("PASS Legacy and quantized USB ownership and release, Linear/Scale silence, trigger transpose, unlocked factory recall with explicit discard");
}
static void storage(void){
    page_to(MODE_PAGE);turn(MODE_ENCODER,-1);block();
    assert(!filter_patch.on);
    Library legacy={0};
    legacy.magic=0x35464d53u;legacy.schema=2;legacy.generation=3;
    legacy.song[1]=(Song){{"F06"},pattern};legacy.tone[1]=(Tone){-99,13,0};
    uint32_t crc=bank_crc_n(&legacy,2116);
    memcpy((uint8_t*)&legacy+2116,&crc,4);
    assert(!blob_save(0,&legacy,2120));
    scan_library();assert(bank.generation==3 && bank.pitch[1].play==2 && bank.tone[1].fine==-99);
    change_mode(2);choose_pitch(&live_pitch,&pattern,2);live_pitch.degree[3]=-512;
    choose_pitch(&live_pitch,&pattern,3);live_pitch.cv[12]=130048;live_pitch.tuning=36;
    PitchLane expected=lane_state();
    fm1_ms+=510;
#ifdef SWARA_F12
    assert(save_entry(1,2,(Label){"F07"},0)==1);
    scan_library();SequenceImage copy;
    assert(bank.generation==3 && pages_index[0].generation==1 && read_entry(1,2,&copy));
    assert(!memcmp(&copy.pitch,&expected,sizeof expected));
#else
    assert(write_record(1,2,(Label){"F07"})==1);
    scan_library();assert(bank.generation==4 && !memcmp(&bank.pitch[2],&expected,sizeof expected));
#endif
    restore_lane((PitchLane){.type=0});kind=1;browse[1]=SEQ_ROM+2;page_to(LOAD);press(BTN_SEL);
    assert(!memcmp(&live_pitch,&expected,sizeof expected) && !step_only && !arp_enabled);
    Library bad=bank;
#ifdef SWARA_F12
    bank.pitch[2]=copy.pitch;bad=bank;
#endif
    bad.pitch[2].cv[12]++;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=bank;bad.pitch[2].degree[3]--;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=bank;bad.pitch[2].tuning=37;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    puts("PASS legacy schema 2 migration, independent pitch-lane recall, CRC-protected range rejection and tuning limits");
}
int main(void){boot_controls();edits();
#ifdef SWARA_F12_RC
    page_lights();
#endif
routes();storage();}
