/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Two independent host processes exchange only the emulated flash image. */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void press(unsigned b){controls(1u<<b);}
static void turn(unsigned k,int delta){host_enc[k]=delta;controls(0);}
static void blocks(unsigned n){
    for(unsigned b=0;b<n;b++){
        int32_t pcm[512]={0};
        publish();app_audio(pcm,256);cloud_service();fm1_ms+=6;
        save_tick();setup_tick();
    }
}
static const FxPatch hd={FX_DELAY,97,46,1},leg={FX_DUB,13,35,0};
static const CloudPatch wet={84,109,67,1},dry={1,2,3,0};
static const Preferences expected={{1,3,9,1,147,1},1,1,1,0,0,3,1};
static void check_prefs(Preferences p){
    Preferences live=preferences();
    assert(!memcmp(&live,&p,sizeof p));
}
static void check_fx(int which){
    assert(delay_legacy==which);
    assert(!memcmp(&pair.motion.fx,which?&leg:&hd,sizeof hd));
    assert(!memcmp(&space,which?&dry:&wet,sizeof wet));
}
static void change_fx(int which){
    FxPatch f=which?leg:hd;
    CloudPatch c=which?dry:wet;
    press(BTN_FX);
    turn(ENC_KNOB1,f.program-pair.motion.fx.program);
    turn(ENC_KNOB2,f.x-pair.motion.fx.x);
    turn(ENC_KNOB3,f.y-pair.motion.fx.y);
    turn(ENC_KNOB4,f.on-pair.motion.fx.on);
    if(delay_legacy!=which)press(BTN_SEL);
    turn(ENC_SELECT,1);
    turn(ENC_KNOB1,c.mix-space.mix);turn(ENC_KNOB2,c.decay-space.decay);
    turn(ENC_KNOB3,c.damp-space.damp);turn(ENC_KNOB4,c.on-space.on);
    check_fx(which);
}
static void save_panel(unsigned slot,int which,int overwrite_slot){
    change_fx(which);
    pattern.swing=which?22:64;
    destination[0]=slot;
    blocks(105);
    press(BTN_SAVE);
    assert(kind==0 && nav.page==SAVE && destination[0]==slot);
    assert(!save_pause && !sequence_prompt);
    turn(ENC_KNOB2,1);assert(sequence_answer==2);
    test_usb_active=1;press(BTN_SEL);
    if(overwrite_slot){assert(overwrite);press(BTN_SEL);}
    blocks(3);assert(save_pending && pending_reason()==SAVE_USB && !save_pause);
    test_usb_active=0;
    int paused=0;
    for(int i=0;i<30000 && save_pending;i++){
        blocks(1);
        if(save_pause && !slots[current].pair.motion.fx.on)paused=1;
    }
    if(!which)assert(paused && space.on && pair.motion.fx.on);
    assert(status==1 && !save_pause);
    check_fx(which);
    blocks(2);
}
static void recall_panel(unsigned slot){
    page_to(LOAD);kind=0;browse[0]=SOUND_ROM+slot;
    press(BTN_SEL);if(nav.page==DISCARD)press(BTN_SEL);
    assert(status==5 && nav.page==HOME);
}
static void single_edits(void){
    // Changing even one preference must schedule a write. Undo before
    // settling must cancel it without touching either journal.
    const int edits[][3]={
        {GLOBAL,ENC_KNOB1,-1},{GLOBAL,ENC_KNOB2,1},{GLOBAL,ENC_KNOB3,-1},
        {G_MIDI,ENC_KNOB1,1},{G_MIDI,ENC_KNOB2,1},{G_MIDI,ENC_KNOB3,1},
        {G_MIDI,ENC_KNOB4,1},{G_CLOCK,ENC_KNOB1,1},{G_CLOCK,ENC_KNOB2,1},
        {G_CLOCK,ENC_KNOB3,1},{ENV1,ENC_SELECT,-1},{HOME,ENC_SELECT,1},
        {CLOCK,ENC_KNOB1,1}
    };
    Preferences boot=preferences();
    for(unsigned i=0;i<sizeof edits/sizeof *edits;i++){
        page_to(edits[i][0]);
        turn(edits[i][1],edits[i][2]);setup_tick();
        assert(dirty && !prefs_writes);
        turn(edits[i][1],-edits[i][2]);setup_tick();
        assert(!dirty && !prefs_writes);check_prefs(boot);
    }
    press(BTN_OCT_UP);assert(dirty);press(BTN_OCT_DOWN);
    assert(!dirty && !prefs_writes);check_prefs(boot);
    puts("PASS individual dirty and undo checks for all GLOBAL preferences including three tempo entry points");
}
static void panel_workflow(void){
    // Exercise the real key/encoder path, including cancellation in both
    // pending states. No service is allowed to bypass overwrite consent.
    page_to(HOME);destination[0]=0;pattern_dirty=0;
    press(BTN_SAVE);assert(sequence_answer==2 && !save_pause);
    turn(ENC_KNOB2,-1);assert(sequence_answer==1);
    unsigned writes=test_writes;
    press(BTN_SEL);assert(overwrite && !save_pending);
    press(BTN_SAVE);assert(overwrite && !save_pending);
    screen(1);write_ppm_as("build/host/remove-link.ppm");
    test_usb_active=1;press(BTN_SEL);blocks(2);
    assert(save_pending==1 && users[0].linked);screen(1);
    write_ppm_as("build/host/save-usb.ppm");
    press(BTN_HOME);test_usb_active=0;blocks(500);
    assert(!save_pending && test_writes==writes && users[0].linked);
    press(BTN_SAVE);turn(ENC_SELECT,2);
    assert(destination[0]==2 && sequence_answer==1);
    turn(ENC_KNOB2,1);assert(sequence_answer==2 && destination[0]==2);
    turn(ENC_KNOB3,1);turn(ENC_KNOB4,1);
    assert(letter==1);screen(1);write_ppm_as("build/host/save.ppm");
    midi_sustain=1;press(BTN_SEL);blocks(5);
    assert(save_pending==1 && pending_reason()==SAVE_PEDAL && !save_pause);
    midi_sustain=0;
    for(int i=0;i<1000 && save_pending==1;i++)blocks(1);
    assert(save_pending==2);press(BTN_HOME);blocks(3);
    assert(!save_pending && test_writes==writes);
    page_to(STEPS);press(BTN_SAVE);assert(kind==1);
    turn(ENC_SELECT,3);press(BTN_SEL);blocks(500);
    assert(!save_pending && test_writes==writes+1 && status==1);
    SequenceImage saved;assert(read_entry(1,3,&saved));
    page_to(GLOBAL);press(BTN_SAVE);press(BTN_SEL);blocks(500);
    assert(status==1 && !save_pause && !save_pending && !prefs_writes);
    puts("PASS SAVE direct include, linked removal consent, USB/pedal wait, HOME cancel, sequence and no-op Setup");
}
static void save_fixture(void){
    // Exercise both delay modes and both lock states during save. The final
    // locked overwrite must still capture new values, including the wet switch.
    save_panel(0,1,0);
    save_panel(1,1,0);
    page_to(GLOBAL);turn(ENC_KNOB2,1);assert(fx_lock);
    save_panel(0,0,1);
    change_fx(1);recall_panel(0);check_fx(1);
    page_to(GLOBAL);turn(ENC_KNOB2,-1);turn(ENC_KNOB3,-1);
    pattern.swing=17;recall_panel(0);check_fx(0);assert(pattern.swing==64);
    assert(test_writes==3);
    puts("PASS paused overwrite under FX LOCK, panel unlock restores Delay HD 97/46 On + Clouds 84/109/67 On + linked swing 64");

    page_to(GLOBAL);turn(ENC_KNOB1,-1);turn(ENC_KNOB2,1);
    page_to(G_MIDI);turn(ENC_KNOB1,9);turn(ENC_KNOB2,1);
    turn(ENC_KNOB3,1);turn(ENC_KNOB4,1);
    page_to(G_CLOCK);turn(ENC_KNOB1,1);turn(ENC_KNOB3,1);
    for(int i=0;i<27;i++){turn(ENC_KNOB2,1);setup_tick();}
    press(BTN_OCT_UP);page_to(ENV2);turn(ENC_SELECT,1);
    check_prefs(expected);
    assert(dirty && !prefs_writes && !save_pause);
    blocks(300);assert(dirty && !prefs_writes);
    press(BTN_PLAY);blocks(500);
    assert(clk_run && dirty && !prefs_writes && !save_pause);
    press(BTN_PLAY);blocks(1);
    assert(!clk_run);
    // Let the real Classic/board/Clouds chain settle naturally.
    for(unsigned i=0;i<30000 && dirty;i++)blocks(1);
    if(dirty)fprintf(stderr,"pending: silent=%u busy=%d ready=%d reason=%u trip=%u\n",
                     silent_blocks,setup_busy(),setup_ready(1),save_inputs(),cloud_trip);
    assert(!dirty && !save_pause && !prefs_erases && prefs_writes==1);
    page_to(G_CLOCK);turn(ENC_KNOB2,1);blocks(500);
    assert(dirty && prefs_writes==1);
    turn(ENC_KNOB2,-1);blocks(1500);assert(!dirty && prefs_writes==1);
    check_prefs(expected);
    puts("PASS twelve explicit GLOBAL controls coalesced, playback deferral, natural tail, no automatic mute, minimum interval and no-op undo");
}
static void cold_fixture(void){
    check_prefs(expected);
    assert(!dirty && !setup_failed && !clk_run && !clk_ext_lock && !mono.count);
    assert(midi_ch==9 && click_on && cfg.tempo==147 && !pc_pending && !cloud_trip && !filter_trip);
    change_fx(1);recall_panel(0);check_fx(1);
    assert(pattern.swing==64 && cfg.tempo==120 && preferred_tempo==147 && !dirty);
    for(int source=1;source<=2;source++){
        for(int lock=0;lock<=1;lock++){
            page_to(GLOBAL);turn(ENC_KNOB2,lock?1:-1);
            change_fx(1);pattern.swing=9;pattern_dirty=0;
            program_message(source,0xb8,0,0);
            program_message(source,0xc8,0,0);assert(pc_pending);program_apply();
            check_fx(lock);assert(pattern.swing==64);
        }
    }
    page_to(GLOBAL);turn(ENC_KNOB2,-1);
    recall_panel(0);check_fx(0);
    recall_panel(1);check_fx(1);assert(pattern.swing==22);
    assert(!test_writes && !prefs_writes);
    puts("PASS independent boot, all 12 GLOBAL values, panel + both PC sources, both locks, embedded tempo kept out of GLOBAL, HD + Legacy exact");
}
static void idle_guards(void){
    // A single busy condition is sufficient to interrupt the quiet interval.
    page_to(GLOBAL);turn(ENC_KNOB2,1);assert(!dirty);
    blocks(500);
    page_to(GLOBAL);turn(ENC_KNOB2,-1);
    assert(dirty && !setup_failed);
    fm1_ms+=3000;
    assert(setup_ready(1));
#define HOLD(field,value) do { \
        unsigned old=field;field=value;fm1_ms+=3000;setup_tick(); \
        assert(dirty && !prefs_writes && !save_pause);field=old; \
    } while(0)
    HOLD(test_usb_active,1);HOLD(test_flash_off,1);
    HOLD(mono.patch.gate,1);HOLD(midi_sustain,1);HOLD(clk_run,1);
    HOLD(clk_ext_lock,1);HOLD(clk_source,1);HOLD(mq_w,mq_r+1);
    HOLD(pc_pending,1);HOLD(click_left,1);HOLD(cloud_trip,1);
    HOLD(filter_trip,1);HOLD(loop_status,LOOP_PLAYING);HOLD(record_mode,1);
    HOLD(seq_owned,1);HOLD(silent_blocks,85);
    space.on=1;HOLD(silent_blocks,439);space.on=0;HOLD(cloud_done,cloud_posted+1);
#undef HOLD
    midi_activity=fm1_ms;setup_tick();assert(dirty && !prefs_writes);
    turn(ENC_KNOB2,1);assert(!dirty);
    puts("PASS idle inhibits keys, pedal, clock ownership, queued MIDI, looper, click, fault latches, worker and non-silent blocks");
}
static void protection(void){
    // Remove live tails for the manual-save fault tests only.
    page_to(HOME);clear_all();pause_for_save();blocks(120);
    assert(save_idle());
    unsigned before=prefs_writes;
    uint8_t old=cfg.ch;
    for(unsigned f=2;f<=3;f++){
        cfg.ch=3;setup_changed();fm1_ms+=600;
        prefs_fault=f;assert(store_setup()==4);prefs_fault=0;
        setup_boot();assert(cfg.ch==old);
    }
    cfg.ch=7;setup_changed();fm1_ms+=600;
    prefs_fault=5;assert(store_setup()==1);prefs_fault=0;setup_boot();
    assert(cfg.ch==7 && prefs_writes==before+3);
    prefs_fault=4;assert(initialize_setup()==4 && prefs_writes==before+3);prefs_fault=0;
    // A corrupted latest record must fall back to the last good one.
    test_prefs[0][32*prefs_log.slot+9]^=1;setup_boot();assert(cfg.ch==old);
    // Foreign data after a valid record: no silent erase. Confirm via SYSTEM.
    unsigned library_writes=test_writes;
    memset(test_prefs[0]+2048,33,32);setup_boot();
    assert(!safe_sector() && setup_needs_init() && !library_conflicts());
    cfg.ch=12;setup_changed();fm1_ms+=600;assert(store_setup()==3 && !prefs_erases);
    save_pause=0;page_to(PANIC);turn(ENC_KNOB4,1);press(BTN_SEL);
    assert(!prefs_erases && library_ui_state==1);
    turn(ENC_KNOB1,1);press(BTN_SEL);
    for(int i=0;i<200 && library_ui_state==2;i++){blocks(1);library_ui_tick();}
    assert(status==13 && safe_sector() && prefs_erases==1);
    assert(!setup_needs_init() && test_writes==library_writes);
    turn(ENC_KNOB4,1);assert(!library_ui_state);
    setup_boot();assert(cfg.ch==12);
    PreferenceRecord spare;
    assert(prefs_read(1,0,&spare) && prefs_record_valid(&spare) && spare.prefs.basic.ch==old);
    puts("PASS torn program, CRC damage, lost ACK, read failure, foreign primary, confirmation and verified backup before reclaim");

    memset(test_prefs,255,sizeof test_prefs);
    Setup v1={1,4,10,1,160,1};
    uint32_t header[]={STORE_MAGIC,sizeof v1,bank_crc_n(&v1,sizeof v1)};
    memcpy(test_prefs[0],header,12);memcpy(test_prefs[0]+12,&v1,sizeof v1);
    setup_boot();assert(!memcmp(&cfg,&v1,sizeof cfg) && safe_sector());
    pause_for_save();blocks(120);
    cfg.ch=5;setup_changed();fm1_ms+=600;
    assert(store_setup()==1 && !memcmp(test_prefs[0],header,12));
    setup_boot();assert(cfg.ch==5 && prefs_log.generation==1);
    unsigned erases=prefs_erases;
    for(unsigned i=0;i<254;i++){
        cfg.ch=1+(i%15);setup_changed();fm1_ms+=600;
        assert(store_setup()==1);
    }
    assert(prefs_log.side==1 && prefs_log.next[1]==128 && prefs_erases==erases);
    old=cfg.ch;
    save_pause=0;page_to(HOME);cfg.ch=16;setup_changed();blocks(2000);
    assert(setup_failed && dirty && prefs_erases==erases);
    prefs_fault=1;setup_boot();prefs_fault=0;
    assert(cfg.ch==old && prefs_erases==erases+1);
    setup_boot();assert(cfg.ch==old && !prefs_log.next[0]);
    cfg.ch=16;setup_changed();blocks(600);
    assert(!dirty && prefs_log.side==0 && prefs_erases==erases+1);
    setup_boot();assert(cfg.ch==16);
    memset(test_prefs[1],0x57,4096);setup_boot();
    assert(prefs_log.foreign[1] && prefs_erases==erases+1);
    page_to(PANIC);turn(ENC_KNOB4,1);
    assert(!setup_needs_init() && !library_ui_state && uniform(test_prefs[1],4096,0x57));
    prefs_fault=4;setup_boot();prefs_fault=0;
    assert(!prefs_log.readable && !setup_needs_init());
    turn(ENC_KNOB4,1);assert(!library_ui_state && prefs_erases==erases+1);
    assert(test_writes==library_writes);
    puts("PASS legacy v1 migration, dual-log rotation, no automatic live erase, interrupted erase recovery, foreign spare protected");
}
static void endurance(void){
    memset(test_prefs,255,sizeof test_prefs);
    setup_boot();save_pause=0;page_to(HOME);space.on=pair.motion.fx.on=0;
    blocks(500);
    unsigned w=prefs_writes,erases=prefs_erases;
    cfg.ch=1;setup_changed();prefs_fault=4;blocks(400);
    if(!setup_failed)fprintf(stderr,"global retry dirty=%d ready=%d reason=%d busy=%d silence=%d now=%u active=%u interval=%u writes=%u/%u ch=%d\n",dirty,setup_ready(1),storage_reason(),setup_busy(),silent_blocks,fm1_ms,setup_activity,setup_last_write,prefs_writes,w,cfg.ch);
    assert(dirty && setup_failed && prefs_writes==w);
    prefs_fault=0;blocks(2000);
    assert(!dirty && prefs_writes==w+1 && !setup_failed);
    assert(store_setup()==1 && prefs_writes==w+1);
    // Keep alternating through more than four log retirements.
    for(unsigned i=1;i<770;i++){
        cfg.ch=1+i%15;setup_changed();fm1_ms+=600;
        assert(store_setup()==1);
        if(i%128==1){
            uint8_t expected_ch=cfg.ch;
            setup_boot();assert(cfg.ch==expected_ch);
        }
    }
    assert(prefs_erases==erases+6 && prefs_writes==w+770);
    memset(test_prefs[1],0x57,4096);setup_boot();
    for(unsigned i=0;i<126;i++){
        cfg.ch=1+(i+3)%15;setup_changed();fm1_ms+=600;assert(store_setup()==1);
    }
    assert(prefs_log.next[0]==128);
    cfg.ch=16;setup_changed();fm1_ms+=600;
    assert(store_setup()==3 && prefs_erases==erases+6);
    assert(uniform(test_prefs[1],4096,0x57));
    puts("PASS transient GLOBAL retry, no-op, six retired logs and full primary with protected foreign spare");
    memset(test_prefs,255,sizeof test_prefs);
    PreferenceRecord rec={.magic=PREF_MAGIC,.generation=UINT32_MAX,
                          .prefs=preferences(),.version=2};
    rec.crc=bank_crc_n(&rec,sizeof rec-4);
    assert(prefs_append(0,127,&rec));
    setup_boot();assert(prefs_log.generation==UINT32_MAX);
    cfg.ch=2;setup_changed();fm1_ms+=600;
    assert(store_setup()==1 && prefs_log.generation==2 && prefs_log.side==1);
    cfg.ch=3;setup_changed();fm1_ms+=600;
    assert(store_setup()==1 && prefs_log.generation==3);
    erases=prefs_erases;
    test_usb_active=1;prefs_maintenance_boot();test_usb_active=0;
    assert(prefs_erases==erases);
    prefs_fault=6;setup_boot();prefs_fault=0;
    assert(prefs_erases==erases+1 && cfg.ch==3 && prefs_verified(&prefs_log));
    setup_boot();assert(cfg.ch==3 && !prefs_log.next[0] && prefs_erases==erases+2);
    puts("PASS settings generation wrap, pre-stream maintenance, USB veto and interrupted retirement");

}
int main(int argc,char **argv){
    assert(argc==3);
    int reading=!strcmp(argv[1],"read");
    if(reading){
        FILE *f=fopen(argv[2],"rb");assert(f);
        assert(fread(test_store,1,sizeof test_store,f)==sizeof test_store);
        assert(fread(test_prefs,1,sizeof test_prefs,f)==sizeof test_prefs && fgetc(f)==EOF);
        assert(!fclose(f));prefs_fixture=test_initialized=1;
    }
    instrument_boot();setup_boot();scan_library();publish();fm1_ms=2000;
    if(reading){cold_fixture();idle_guards();panel_workflow();protection();endurance();}
    else{
        assert(!strcmp(argv[1],"write"));
        single_edits();save_fixture();
        FILE *f=fopen(argv[2],"wb");assert(f);
        assert(fwrite(test_store,1,sizeof test_store,f)==sizeof test_store);
        assert(fwrite(test_prefs,1,sizeof test_prefs,f)==sizeof test_prefs);
        assert(!fclose(f));
    }
}
