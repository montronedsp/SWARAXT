/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main host_main
#include "swara.c"
#undef main
#include <assert.h>

static void press(unsigned b){controls(1u<<b);}
static void turn(unsigned k,int n){host_enc[k]=n;controls(0);}
#ifdef SWARA_F12_RC
static void complete_save(void){
    for(int i=0;i<500 && save_pending;i++){
        int32_t pcm[512]={0};
        publish();app_audio(pcm,256);cloud_service();fm1_ms+=6;save_tick();
    }
    assert(!save_pending);
}
#endif
static void save_dialog(int yes){
    press(BTN_SAVE);assert(nav.page==SAVE && !sequence_prompt);
#ifdef SWARA_F12_RC
    unsigned writes=test_writes;
    press(BTN_SAVE);assert(test_writes==writes && !save_pending);
    turn(ENC_KNOB2,yes?1:-1);assert(sequence_answer==1+yes);screen(1);
    press(BTN_SEL);complete_save();
#else
    press(BTN_SEL);assert(sequence_prompt && !sequence_answer);screen(1);
    unsigned writes=test_writes;
    press(BTN_SAVE);assert(test_writes==writes && !sequence_answer);
    turn(ENC_SELECT,yes?1:-1);assert(sequence_answer==1+yes);screen(1);
    press(BTN_SEL);
#endif
}
static void legacy(void){
    Library b={0};b.magic=0x35464d53u;b.generation=42;
    capture(&b.patch[15],&mono.patch,&pair,&filter_patch,(Label){"F05"});
    b.song[7]=(Song){{"SEQ"},pattern};b.tone[15]=(Tone){85,11,0};
    b.pitch[7].play=1;b.fx[15]=(FxPatch){2,65,21,1};
    for(unsigned version=1;version<=4;version++){
        unsigned length=version==1?2056:version==2?2120:version==3?2920:2984;
        Library raw=b;raw.schema=version;
        uint32_t crc=bank_crc_n(&raw,length-4);
        memcpy((uint8_t*)&raw+length-4,&crc,4);
        memset(host_blob,0,sizeof host_blob);
        assert(!blob_save(0,&raw,length));scan_library();
        SoundImage x;SequenceImage y;
        assert(bank.generation==42 && read_entry(0,15,&x) && read_entry(1,7,&y));
        assert(!strcmp(x.patch.name.text,"F05") && x.tone.fine==(version>=2?85:0));
        assert(x.fx.program==(version==4?2:1) && y.pitch.play==(version>=3?1:2));
        assert(!test_writes && !x.linked && !read_entry(0,16,&x));
    }
    puts("PASS F05 through F10 legacy fallback, 4 schema versions, read-only");
}
static void dialog(void){
    pattern=(Pattern)INIT_PATTERN;pattern.cell[3]=(Cell){61,SEQ_TIE,96,10};
    pattern.mode=2;pattern.direction=4;pattern.swing=59;pattern.groove=2;
    pattern.rotation=7;pattern.gate=92;pattern.rhythm=15;pattern.octaves=4;
    cfg.tempo=159;choose_pitch(&live_pitch,&pattern,2);live_pitch.degree[7]=-509;
    choose_pitch(&live_pitch,&pattern,3);live_pitch.cv[11]=129000;
    live_pitch.tuning=36;change_mode(1);
    SequenceImage expected=freeze_sequence(song_name);
    save_dialog(1);
    assert(status==1 && users[0].linked && !strcmp(users[0].name.text,"FLO BASS  "));
    pattern.swing=28;live_pitch.cv[11]=100;
    assert(save_entry(1,0,(Label){"SEPARATE"},0)==1);
    scan_library();cfg.tempo=111;seq_lock=1;assert(load_sound(SOUND_ROM,1)==5);
    assert(pattern.swing==28 && cfg.tempo==111 && live_pitch.cv[11]==100);
    seq_lock=0;assert(load_sound(SOUND_ROM,1)==5);
    SequenceImage got=freeze_sequence(song_name);assert(!memcmp(&expected,&got,sizeof got));
    assert(load_sequence(SEQ_ROM)==5 && pattern.swing==28 && live_pitch.cv[11]==100);
    unsigned before=test_writes;
    save_dialog(0);assert(overwrite);screen(1);press(BTN_HOME);
    assert(test_writes==before && users[0].linked);
    save_dialog(0);assert(overwrite);press(BTN_SEL);
#ifdef SWARA_F12_RC
    complete_save();
#endif
    assert(status==1 && !users[0].linked);
    pattern.swing=88;assert(load_sound(SOUND_ROM,1)==5 && pattern.swing==88);
    assert(test_writes==before+1);
    puts("PASS explicit choice, overwrite, cancel, removal, independent and linked pattern including lanes and ties");
}
static void faults(void){
    SoundImage s;unsigned n=24;
    assert(save_entry(0,n,(Label){"SAFE"},1)==1);
    uint8_t original[4096];memcpy(original,test_store[6],4096);
    for(int f=1;f<=4;f++){
        test_failure=f;
        assert(save_entry(0,n,(Label){"FAIL"},0)==4);
        scan_library();
        assert(!memcmp(original,test_store[6],4096) && read_entry(0,n,&s));
        assert(s.linked && !strcmp(s.patch.name.text,"SAFE"));
        if(f>1)assert(save_entry(0,n,(Label){"RETRY"},0)==3);
        memset(test_store[7],255,4096);scan_library();
    }
    test_failure=0;
    test_store[4][4095]=34;
    assert(save_entry(0,n,(Label){"FOREIGN"},0)==3 && test_store[4][4095]==34);
    test_store[4][4095]=255;
    Sector wire;memcpy(&wire,original,sizeof wire);
    assert(sector_valid(&wire,6) && !sector_valid(&wire,8));
    for(unsigned j=0;j<sizeof wire;j++){
        ((uint8_t*)&wire)[j]^=1;assert(!sector_valid(&wire,6));((uint8_t*)&wire)[j]^=1;
    }
    wire.page.sounds[0].sequence.pitch.cv[15]=130049;
    wire.crc=bank_crc_n(&wire.page,sizeof wire.page);assert(!sector_valid(&wire,6));
    test_store[6][100]^=1;
    assert(!read_entry(0,n,&s) && save_entry(0,n,(Label){"MUTATION"},1)==3);
    memcpy(test_store[6],original,4096);
    assert(save_entry(0,n,(Label){"NEXT"},0)==1);
    test_store[7][33]^=1;scan_library();
    assert(read_entry(0,n,&s) && !strcmp(s.patch.name.text,"SAFE"));
    assert(save_entry(0,n,(Label){"RETRY"},0)==3);
    memset(test_store[7],255,4096);scan_library();
    puts("PASS torn erase/payload/header, bad readback, 4096 corruptions, foreign neighbor, stale CRC, fallback");
}
static void fill(void){
    SoundImage x;SequenceImage y;
    assert(save_entry(0,128,(Label){"BAD"},0)==4 && save_entry(1,64,(Label){"BAD"},0)==4);
    assert(save_entry(0,0,(Label){" "},0)==4 && !read_entry(0,128,&x) && !read_entry(1,64,&y));
    for(int i=0;i<128;i++){
        mono.patch.timbre=i;pattern.swing=127-i;
        assert(save_entry(0,i,(Label){"SOUND"},i%2)==1);
    }
    for(int i=0;i<64;i++){
        pattern.swing=i;assert(save_entry(1,i,(Label){"PATTERN"},0)==1);
    }
    scan_library();
    for(int i=0;i<128;i++){
        assert(read_entry(0,i,&x) && x.patch.tmb[0]==i && x.linked==i%2);
        if(x.linked)assert(x.sequence.song.data.swing==127-i);
    }
    for(int i=0;i<64;i++)assert(read_entry(1,i,&y) && y.song.data.swing==i);
    for(int i=0;i<FACTORY_COUNT;++i){
        recall_xt(i+1);assert(save_entry(0,127,(Label){"FACTORY"},1)==1);
        assert(read_entry(0,127,&x));Sound actual;
        capture(&actual,&mono.patch,&pair,&filter_patch,(Label){"FACTORY"});
        assert(!memcmp(&actual,&x.patch,sizeof actual));
        assert(!memcmp(&pair.motion.tone,&x.tone,sizeof(Tone)));
    }
    printf("PASS 128 sounds, 64 patterns, full readback after rescan, %d repeated factory saves\n",FACTORY_COUNT);
}
int main(void){
    apply();instrument_boot();scan_library();filter_patch.on=0;fm1_ms=2000;
    assert(save_idle());legacy();
    uint8_t old[sizeof host_blob];memcpy(old,host_blob,sizeof old);
    play(55,80);assert(save_entry(0,0,(Label){"KEY"},1)==2);stop(55);
    fm1_ms+=600;dialog();
    press(BTN_SAVE);turn(ENC_PRESETS,1);assert(destination[0]==1);
    turn(ENC_PRESETS,-1);assert(destination[0]==127);press(BTN_HOME);
#ifndef SWARA_F12_RC
    faults();
#endif
    fill();
    assert(!memcmp(host_blob,old,sizeof old));
    destination[0]=127;page_to(HOME);press(BTN_SAVE);turn(ENC_PRESETS,1);
    assert(status==12 && destination[0]==127);press(BTN_HOME);
    char id[5];user_number(id,0,128);assert(!strcmp(id,"U128"));
    user_number(id,0,1);assert(!strcmp(id,"U001"));
    user_number(id,1,64);assert(!strcmp(id,"S064"));
    puts("PASS rollback banks unchanged");
}
