/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t pcm[512];
static unsigned hash,peak;
static void block(void){
    publish();
    memset(pcm,0,sizeof pcm);app_audio(pcm,256);
    for(int i=0;i<512;i+=2){
        assert(pcm[i]==pcm[i+1] && abs(pcm[i])<29491);
        if((unsigned)abs(pcm[i])>peak)peak=abs(pcm[i]);
        hash=hash*65599u+(unsigned)pcm[i];
    }
    fm1_ms+=6;
}
static void silent(void){
    for(int i=0;i<400;i++)block();
    for(int i=0;i<512;i++)assert(!pcm[i]);
}
static void press(unsigned k){controls(1u<<k);}
static void turn(unsigned k,int n){host_enc[k]=n;controls(0);}
#ifdef SWARA_F12
// Full migration, corruption and power-cut tests are in f12_store.c.
static void test_storage(void){
    scan_library();fm1_ms=1000;
    turn(ENC_PRESETS,SOUND_ROM-2);press(BTN_SEL);assert(pair.sub==64);
    page_to(OSC1);turn(ENC_KNOB2,5);turn(ENC_PRESETS,1);press(BTN_SEL);assert(nav.page==DISCARD);
    press(BTN_HOME);assert(mono.patch.timbre==50 && !test_writes);
    press(BTN_SAVE);turn(ENC_KNOB3,1);turn(ENC_KNOB4,1);
    assert(letter==1 && draft.text[1]=='N');
    press(BTN_SAVE);assert(status==2 && !test_writes);fm1_ms+=501;
    press(BTN_SAVE);turn(ENC_SELECT,-1);press(BTN_SEL);assert(status==1 && test_writes==1);
    pattern.rotation=1;pattern.length=2;
    assert(save_entry(1,1,(Label){"BEAT"},0)==1);
    // Keep an occupied next destination for the running-transport
    // refusal in test_play. Empty has a different, earlier refusal.
    assert(save_entry(1,2,(Label){"NEXT"},0)==1);
    pattern=(Pattern)INIT_PATTERN;factory_sound(0);
    page_to(STEPS);turn(ENC_PRESETS,1);turn(ENC_KNOB1,1);turn(ENC_SELECT,SEQ_ROM+1);press(BTN_SEL);
    assert(nav.page==HOME && pattern.length==2 && pattern.rotation==1);
}
#else
static void test_storage(void){
    scan_library();assert(!bank.generation && !host_blob[0][0]);
    fm1_ms=1000;
    Label name={"MY BASS"};
    host_blob[1][sizeof host_blob[1]-1]=17;
    assert(write_record(0,0,name)==3 && host_blob[1][sizeof host_blob[1]-1]==17);
    memset(host_blob,0,sizeof host_blob);
    host_blob[0][22]=1;assert(write_record(0,0,name)==3);host_blob[0][22]=0;
    assert(write_record(0,16,name)==4 && write_record(1,8,name)==4);
    assert(write_record(0,0,(Label){"   "})==4);
    play(60,90);assert(write_record(0,0,name)==2);stop(60);
    mk_pedal(1);assert(write_record(0,0,name)==2);mk_pedal(0);
    clock_start();assert(write_record(0,0,name)==2);clk_req=0;
    filter_patch.on=1;assert(write_record(0,0,name)==2);filter_patch.on=0;
    clk_ext_quarter=22050;assert(write_record(0,0,name)==2);clk_ext_quarter=0;
    // The first browser detent is real, loading is explicit, cancellation is lossless.
#ifdef SWARA_F11
    turn(ENC_PRESETS,SOUND_ROM-2); // Amber Bass before Glass FM and Follow!
#elif defined(SWARA_F07)
    turn(ENC_PRESETS,SOUND_ROM-1);
#else
    turn(ENC_PRESETS,SOUND_ROM-2);
#endif
    assert(nav.page==LOAD && browse[0]==SOUND_ROM-2 && !pair.sub);
    press(BTN_SEL);assert(pair.sub==64 && !sound_dirty);
#ifdef SWARA_F07
    page_to(OSC1);turn(ENC_KNOB2,5);
#else
    turn(ENC_KNOB4,5);
#endif
    assert(sound_dirty && mono.patch.timbre==50);
    turn(ENC_PRESETS,1);press(BTN_SEL);assert(nav.page==DISCARD);
    press(BTN_HOME);assert(mono.patch.timbre==50 && !bank.generation);
    press(BTN_SAVE);turn(ENC_KNOB3,1);turn(ENC_KNOB4,1);
    assert(letter==1 && draft.text[1]=='N');
    press(BTN_SAVE);assert(status==2 && !bank.generation);
    fm1_ms+=501;press(BTN_SAVE);assert(status==1 && !sound_dirty && bank.generation==1);
    press(BTN_SAVE);press(BTN_SEL);assert(overwrite && bank.generation==1);
    press(BTN_HOME);assert(bank.generation==1);
    page_to(STEPS);turn(ENC_KNOB1,8);turn(ENC_KNOB4,12);
    assert(pattern_dirty && !sound_dirty && pattern.cell[0].note==56);
    press(BTN_SAVE);assert(kind==1);fm1_ms+=501;press(BTN_SAVE);
    assert(bank.generation==2 && !pattern_dirty && active_copy==1);
    scan_library();assert(bank.generation==2 && bank.song[0].data.cell[0].cc==12);
    Library good=bank;
    for(unsigned j=0;j<sizeof good;j++){
        host_blob[1][4+j]^=1;scan_library();assert(bank.generation==1 && active_copy==0);
        host_blob[1][4+j]^=1;
    }
    host_blob[1][0]=0;scan_library();assert(bank.generation==1 && write_record(0,1,name)==3);
    host_blob[1][0]=1;scan_library();assert(same_bytes(&bank,&good,sizeof good));
    // Checksummed but out of domain.
    Library bad=good;
    bad.patch[0].route[5].source=255;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=good;bad.song[0].data.division=12;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=good;bad.patch[0].name.text[10]='X';bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=good;bad.schema=99;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    for(unsigned i=0;i<16;++i){
        pair.shape[0]=i;pair.motion.mod[0]=(Route){-63,5,26};
        assert(write_record(0,i,name)==1);
    }
    for(unsigned i=0;i<8;i++){
        pattern.rotation=i;pattern.length=i+1;
        assert(write_record(1,i,(Label){"BEAT"})==1);
    }
    scan_library();assert(bank.generation==26);
    for(unsigned i=0;i<16;i++)assert(bank.patch[i].shape[0]==i);
    for(unsigned i=0;i<8;i++)assert(bank.song[i].data.rotation==i);
    press(BTN_SAVE);press(BTN_SAVE);press(BTN_SAVE);
    assert(bank.generation==27 && !host_set[0]);
    for(unsigned i=2;i<NBLOB;i++)assert(blank_bytes(i,0));
    // Recall leaves note owner, sequence, channel, CC state and board selection untouched.
    play(66,87);pair.motion.pressure=46;filter_patch.on=1;unsigned strike=mono.patch.strike;
    Pattern prior=pattern;Setup globals=cfg;
    recall(&bank.patch[4]);
    Sound recovered;capture(&recovered,&mono.patch,&pair,&filter_patch,patch_name);
    assert(same_bytes(&recovered,&bank.patch[4],sizeof recovered));
    assert(same_bytes(&prior,&pattern,sizeof pattern) && same_bytes(&globals,&cfg,sizeof cfg));
    assert(mono.patch.note==66 && mono.patch.strike==strike && mono.patch.gate && pair.motion.pressure==46 && filter_patch.on);
    filter_patch.on=0;stop(66);factory_sound(0);
    page_to(STEPS);turn(ENC_PRESETS,1);turn(ENC_KNOB1,1);turn(ENC_SELECT,1);press(BTN_SEL);
    assert(nav.page==HOME && pattern.length==2 && pattern.rotation==1);
    printf("PASS sound/sequence isolation, 16+8 slots, readback, dirty/overwrite guards, foreign data, %zu damaged copies and malformed records\n",sizeof good);
}
#endif
static void test_rec(void){
    pattern=(Pattern)INIT_PATTERN;pattern_dirty=0;
    press(BTN_REC);assert(nav.page==STEPS && !record_mode && !step_keys);
    play(70,101);press(BTN_SEL);assert(step_keys);
    unsigned selected=0;
    for(int i=0;i<27;i++){
        assert(select_white(i));assert(mono.count==1 && mono.patch.note==70);
        if(i==0 || selected!=step_cursor){assert(i==0 || selected+1==step_cursor);selected=step_cursor;}
    }
    assert(selected==15 && !pattern_dirty);stop(70);assert(!mono.patch.gate);
    press(BTN_REC);assert(!step_keys && record_mode==1);
    incoming_note(1,45,91);incoming_note(1,45,0);
    assert(step_cursor==0 && pattern.cell[15].note==45 && pattern.cell[15].velocity==80);
    incoming_note(1u<<16,79,127);incoming_note(1u<<16,79,0);
    assert(step_cursor==1 && pattern.cell[0].note==79 && pattern.cell[0].velocity==112);
    press(BTN_HOME);assert(!record_mode && !step_keys);
    page_to(PLAYMODE);press(BTN_SEL);assert(pattern.cell[0].note==48);
    press(BTN_SEL);assert(pattern.cell[0].note==79);
    page_to(CLOCK);press(BTN_REC);assert(record_mode==2 && !clk_run);
    play(75,77);stop(75);assert(pattern.cell[0].note==79);
    press(BTN_PLAY);block();assert(playhead==0);
    play(44,100);stop(44);play(46,102);stop(46);
    assert(pattern.cell[0].note==46 && pattern.cell[1].note==48);
    press(BTN_PLAY);block();assert(!record_mode && playhead==255);
    page_to(STEPS);turn(ENC_SELECT,-1);turn(ENC_KNOB2,2);
    assert(pattern.cell[0].event==SEQ_TIE);
    turn(ENC_KNOB3,-127);turn(ENC_KNOB4,19);
    assert(pattern.cell[0].velocity==0 && pattern.cell[0].cc==15);
    puts("PASS all 27 selection keys, ownership, USB/TRS step entry, live overwrite, undo/redo and disarm");
}
static void test_play(void){
    page_to(HOME);pattern=(Pattern)INIT_PATTERN;
    pattern.length=4;pattern.division=11;pattern.gate=5;
    pattern.cell[0]=(Cell){60,SEQ_NOTE,112,12};
    pattern.cell[1]=(Cell){60,SEQ_TIE,80,7};
    pattern.cell[2]=(Cell){62,SEQ_TIE,80,1};
    pattern.cell[3]=(Cell){62,SEQ_REST,80,1};
    press(BTN_PLAY);block();assert(player.note==60 && generated.patch.gate);
    unsigned strike=player.strike;
    assert(generated.pair.mask==12 && generated.pair.motion.seq1==192 && generated.pair.motion.seq2==192);
    while(playhead==0)block();
    assert(playhead==1 && player.strike==strike && generated.patch.gate);
    while(playhead==1)block();
    assert(playhead==2 && player.strike==strike && player.note==62 && generated.patch.gate);
    while(playhead==2)block();
    assert(!generated.patch.gate);
    while(playhead==3)block();
    assert(player.strike==strike+1);
    pattern.cell[0].event=SEQ_TIE;pattern.cell[3].event=SEQ_NOTE;
    while(playhead!=3)block();
    strike=player.strike;
    while(playhead==3)block();
    assert(player.strike==strike && player.note==60 && player.active);
    play(69,83);press(BTN_PLAY);block();
    assert(!clk_run && mono.patch.gate && voice.gate && voice.strike==mono.patch.strike);
    stop(69);silent();
    pattern=(Pattern)INIT_PATTERN;pattern.mode=TRANSPORT_NOTE;play(67,100);block();
    assert(clk_run && player.note==55 && playhead==0);
    stop(67);block();assert(!clk_run && !generated.patch.gate);
    pattern.mode=TRANSPORT_JAM;play(57,100);block();stop(57);block();
    assert(clk_run && player.transpose==-3);
    for(int i=0;i<120;i++)block();
    assert(clk_run && player.transpose==-3);
    Pattern before=pattern;
    page_to(HOME);turn(ENC_PRESETS,1);press(BTN_SEL);
    assert(clk_run && !memcmp(&before,&pattern,sizeof pattern));
    unsigned left=player.left,oldhead=playhead;
    page_to(CLOCK);turn(ENC_KNOB3,-1);turn(ENC_KNOB2,-3);
    publish();score_begin(&slots[current],&scores[current]);
    assert(player.left==left && oldhead==playhead);
    for(int i=0;i<60;i++)block();
    assert(grid.division==pattern.division && grid.length==13);
    page_to(STEPS);turn(ENC_PRESETS,1);turn(ENC_KNOB1,1);turn(ENC_SELECT,1);press(BTN_SEL);assert(status==11);
    page_to(PANIC);press(BTN_SEL);block();assert(!clk_run && !mono.count && !voice.gate);
    page_to(ARP);assert(!arp_enabled);press(BTN_SEL);play(65,91);play(59,95);block();
    assert(clk_run && player.note==59 && player.velocity==95);
    mk_pedal(1);mk_note(0,65,0);mk_note(0,59,0);block();assert(mono.count==2);
    mk_pedal(0);block();assert(!clk_run && !mono.count);
    play(55,94);play(70,80);block();assert(clk_run);
    press(BTN_PLAY);block();assert(!clk_run);
    stop(70);block();assert(!clk_run && mono.count==1 && !voice.gate);
    stop(55);block();
    clock_rt(0xfa);block();assert(clk_ext_lock && clk_run);
    play(63,80);block();stop(63);block();assert(clk_run && !generated.patch.gate);
    clock_rt(0xfc);block();assert(!clk_run);
    clock_rt(0xfb);block();assert(clk_run && playhead==0);
    clock_rt(0xfc);block();press(BTN_SEL);assert(!arp_enabled);
    clk_ext_quarter=22050;page_to(CLOCK);turn(ENC_KNOB1,40);assert(cfg.tempo==120 && status==6);
    clk_ext_quarter=0;
    puts("PASS Free, Note and Jam, held key on Stop, no restart on fallback, same/changed/loop ties, rests, transposition, SEQ LOCK, arp pedal, panic, MIDI transport and tempo lock");
}
static void clock_checks(void){
    clear_all();factory_sound(0);pattern=(Pattern)INIT_PATTERN;pattern.division=7;
    cfg.tempo=120;apply();block();
    clock_start();
    unsigned quarter=clock_quarter();
    for(unsigned i=1;i<=2000;++i){
        block();
        unsigned step=(i*256-1)*4/quarter;
        assert(playhead==(step&15));
        assert(player.left==((i*256-1)/(quarter/24)+1)*(quarter/24)-i*256);
    }
    clock_stop();block();
    clock_rt(0xfa);
    for(int tick=0;tick<200;tick++){
        clock_rt(0xf8);
        for(int i=0;i<4;i++)block();
        if(tick>=24)assert(clk_ext() && clk_ext_quarter==24576 && clk_ext_lock && clk_run);
    }
    clock_rt(0xfc);block();assert(!clk_run && !clk_ext_lock && playhead==255);
    fm1_ms+=1001;clock_poll();assert(!clk_ext());
    clock_set_sync(1);clock_rt(0xfa);block();assert(!clk_run && !clk_req);clock_set_sync(0);
    puts("PASS 512000 scheduled frames at 120 BPM, 200 incoming F8 clocks, MIDI stop, clock loss and internal override");
}
static void stress(void){
    clear_all();factory_sound(0);pattern=(Pattern)INIT_PATTERN;filter_patch.on=1;
#ifdef SWARA_F07
    step_only=0;
#endif
    pair.motion.lfo[0].wave=4;
    for(int i=0;i<4;i++)pair.motion.mod[i]=(Route){21,2+i,2+i};
    pattern.division=11;pattern.swing=127;clk_tempo=240;
    block();clock_start();
    for(unsigned i=0;i<8192;i++){
        if(!(i%157)){
            arp_enabled^=1;pattern.groove=(i/157)%6;pattern.length=1+(i%16);
            pattern.direction=i%5;pattern.octaves=1+(i%4);pattern.rhythm=i%16;
            pair.op=i%14;
        }
        if(!(i%59))play(1+i%127,100);
        if(i%59==48)stop(1+(i-48)%127);
        block();assert(playhead<16 && !filter_trip);
        for(int j=0;j<4;j++)assert(abs(board.pole[j])<=8*FQ);
    }
    assert(peak>1000);
    printf("PASS 8192 Classic transport callbacks, peak %u hash %08x\n",peak,hash);
}
int main(void){
    test_storage();test_rec();test_play();clock_checks();stress();
}
