/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Included by save_midi.c after the production wire parser fixture. */
static void pc(unsigned trs,unsigned ch,unsigned program){
    if(trs){um_byte(0xc0|ch);um_byte(program);}
    else packet(0xc0|ch,program,0);
}
static void cc(unsigned trs,unsigned ch,unsigned n,unsigned value){
    if(trs)jack(0xb0|ch,n,value);
    else packet(0xb0|ch,n,value);
}
static void program_tests(void){
    clear_all();clock_set_sync(1);block();filter_patch.on=0;for(int j=0;j<110;j++)block();
    midi_ch=0;
    assert(!pc_enabled && test_writes==FACTORY_COUNT+3 && save_idle());
    unsigned start=pair.motion.recall;
    cc(0,0,0,1);pc(0,0,10);drain(0);assert(start==pair.motion.recall);
    page_to(G_MIDI);host_enc[ENC_KNOB2]=1;controls(0);assert(pc_enabled);
    pc(0,0,2);drain(0);assert(start==pair.motion.recall);
#ifdef SWARA_F12_RC
    // PC enable is now a GLOBAL edit. Respect the ordinary SAVE settle time.
    for(int i=0;i<100;i++)block();
#endif
    for(int n=0;n<128;n++){
        mono.patch.timbre=n;pattern.swing=n;
#ifdef SWARA_F12_RC
        pair.motion.fx=(FxPatch){FX_DELAY,n,n%64,!!(n&2)};
        delay_legacy=n&1;
        space=(CloudPatch){n,127-n,47,0};
#endif
        assert(save_entry(0,n,(Label){"PROGRAM"},1)==1);
    }
    unsigned writes=test_writes;
#ifdef SWARA_F12_RC
    scan_library();
#endif
    for(unsigned trs=0;trs<2;trs++){
        for(unsigned n=0;n<128;n++){
#ifdef SWARA_F12_RC
            delay_legacy=!(n&1);space=(CloudPatch){0,0,0,1};
            pair.motion.fx=(FxPatch){FX_DUB,1,3,!(n&2)};
#endif
            pc(trs,0,n);drain(0);assert(!loaded_program && mono.patch.timbre==n && browse[0]==SOUND_ROM+n);
#ifdef SWARA_F12_RC
            assert(pair.motion.fx.program==FX_DELAY && pair.motion.fx.on==!!(n&2));
            assert(pair.motion.fx.x==n && pair.motion.fx.y==n%64 && delay_legacy==(n&1));
            assert(!space.on && space.mix==n && space.decay==127-n && space.damp==47);
#endif
        }
        cc(trs,0,0,1);
        for(unsigned n=0;n<128;n++){
            unsigned old=pair.motion.recall;
            pc(trs,0,n);drain(0);
            assert(pair.motion.recall==old+(n<SOUND_ROM));
            if(n<SOUND_ROM){
                assert(browse[0]==n && loaded_program==(n<=FACTORY_COUNT?n:0));
                if(n==13)assert(filter_patch.res==30 && pair.motion.depth_env==12);
#ifdef SWARA_F12_BANK
                if(n==54)assert(!strcmp(patch_name.text,"SPORT SUB"));
                if(n==55)assert(!strcmp(patch_name.text,"UNWANTED T"));
                if(n==56)assert(!strcmp(patch_name.text,"VOWEL DRON"));
                if(n==57)assert(!strcmp(patch_name.text,"AMBER BASS"));
                if(n==58)assert(!strcmp(patch_name.text,"GLASS FM"));
#endif
            }
        }
        start=pair.motion.recall;
        cc(trs,0,32,1);pc(trs,0,12);drain(0);assert(pair.motion.recall==start);
        cc(trs,0,32,0);cc(trs,0,0,127);pc(trs,0,12);drain(0);assert(pair.motion.recall==start);
        cc(trs,0,0,0);drain(0);
    }
    cc(0,0,0,1);pc(1,0,15);drain(0);assert(mono.patch.timbre==15);
    pc(0,1,16);drain(0);assert(mono.patch.timbre==16);
    pc(0,0,12);drain(0);assert(loaded_program==12);
    midi_ch=16;pc(0,0,13);drain(0);assert(loaded_program==12);
    pc(1,15,12);drain(0);assert(!loaded_program && mono.patch.timbre==12);
    midi_ch=0;program_reset();
    pc(1,0,66);drain(1);assert(pc_pending);
    trs_lost=1;drain(1);assert(!pc_pending && !trs_lost);
    drain(0);assert(mono.patch.timbre==12);
    for(int i=0;i<60;i++)pc(i%2,0,i);
    start=pair.motion.recall;drain(1);
    assert(pc_pending && pair.motion.recall==start && save_reason()==SAVE_MIDI);
    drain(0);assert(pair.motion.recall==start+1 && mono.patch.timbre==59);
    um_byte(0xc0);um_byte(110);um_byte(111);um_byte(112);drain(0);assert(mono.patch.timbre==112);
    pattern_dirty=0;
    for(unsigned flags=0;flags<4;flags++){
        fx_lock=flags&1;seq_lock=(flags>>1)&1;
        pattern.swing=44;TEST_BOARD_MODE(1);space.on=1;pair.motion.fx=(FxPatch){FX_DELAY,94,19,1};
        start=pair.motion.recall;
        pc(0,0,33);drain(0);
        assert(TEST_FINE_SELECTED==fx_lock && space.on==fx_lock && pair.motion.fx.on==fx_lock);
        assert(pair.motion.recall==start+!fx_lock && pattern.swing==(seq_lock?44:33));
    }
    fx_lock=seq_lock=0;space.on=pair.motion.fx.on=0;TEST_BOARD_MODE(0);
    cc(0,0,64,127);packet(0x90,54,94);packet(0x80,54,0);pc(1,0,1);drain(0);
    assert(mono.count==1 && midi_sustain && mono.patch.timbre==1 && pattern.swing==44);
    cc(0,0,64,0);drain(0);assert(!mono.count && !midi_sustain);
    clock_set_sync(0);packet(0xfa,0,0);packet(0xf8,0,0);block();
    pc(0,0,10);drain(0);
    assert(clk_run && clk_ext_lock && pattern.swing==44 && mono.patch.timbre==10);
    packet(0xfc,0,0);block();clock_set_sync(1);block();
    page_to(SAVE);pc(0,0,42);drain(0);assert(mono.patch.timbre==10);
    page_to(DISCARD);pc(0,0,43);drain(0);assert(mono.patch.timbre==10);
    page_to(HOME);pattern_dirty=1;pc(0,0,8);drain(0);assert(pattern.swing==44);
    assert(test_writes==writes && !filter_patch.on);
    pc_enabled=0;pattern_dirty=0;factory_sound(0);clock_set_sync(0);
    puts("PASS 512 USB/TRS PC cases, CC0/32, disabled, empty, Omni, channel, burst coalescing, locked FX and seq, pedal, clock, protected edits, no writes");
}
