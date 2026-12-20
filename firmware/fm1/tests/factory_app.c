/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static void turn(unsigned k,int n){host_enc[k]=n;controls(0);}
static void accept(void){controls(1u<<BTN_SEL);}
static void select_sound(unsigned id){
    page_to(HOME);
    turn(ENC_PRESETS,id==browse[0]?SOUND_ROM+SOUNDS:(int)sound_position(id)-(int)sound_position(browse[0]));
    assert(nav.page==LOAD && !kind && browse[0]==id);
    accept();
    assert(nav.page==HOME && !sound_dirty);
}
static void library_tests(FILE *dump){
    scan_library();apply();publish();
    assert(!bank.generation && !filter_patch.on && !loaded_program);
    assert(splash_draw(0));
    fm1_ms=1899;assert(splash_draw(0));fm1_ms=1900;assert(!splash_draw(0));
    fm1_ms=0;splash_active=1;play(60,95);assert(!splash_draw(0) && mono.patch.gate);
    stop(60);splash_active=1;
    turn(ENC_PRESETS,1);
#ifdef SWARA_F07
    assert(!splash_draw(0) && nav.page==LOAD && browse[0]==12);
    // Walk the actual browser across every group and its wrap in both directions.
#ifdef SWARA_F12_BANK
    static const unsigned expected[]={12,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
       32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,
       1,2,3,4,5,6,7,8,9,10,11,0,57,58,13};
    _Static_assert(sizeof expected/sizeof *expected==SOUND_ROM && SOUND_ROM==59,"compact browser");
    assert(!strcmp(programs[52].title,"Ibiza Bass") && !strcmp(programs[53].title,"Sport Sub"));
    assert(!strcmp(programs[54].title,"Unwanted Truths") && !strcmp(programs[55].title,"Vowel drone"));
#elif defined(SWARA_F11)
    static const unsigned expected[]={12,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
       32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,
       1,2,3,4,5,6,7,8,9,10,11,0,58,59,13,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75};
#else
    static const unsigned expected[]={12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,
       32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,
       1,2,3,4,5,6,7,8,9,10,11,0,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75};
#endif
    for(unsigned position=0;position<SOUND_ROM+SOUNDS;position++){
        assert(browse[0]==(position>=SOUND_ROM?position:expected[position]) && sound_position(browse[0])==position);
        turn(ENC_SELECT,1);
    }
    assert(browse[0]==12);
    for(int position=SOUND_ROM+SOUNDS-1;position>=0;position--){
        turn(ENC_KNOB2,-1);assert(browse[0]==(position>=SOUND_ROM?position:expected[position]));
    }
    turn(ENC_KNOB3,1);assert(browse[0]==52);
    turn(ENC_KNOB3,1);assert(browse[0]==1);
    turn(ENC_KNOB3,1);assert(browse[0]==0);
    turn(ENC_KNOB3,1);assert(browse[0]==SOUND_ROM-2);
    turn(ENC_KNOB3,1);assert(browse[0]==SOUND_ROM);
    turn(ENC_KNOB3,1);assert(browse[0]==12);
#ifdef SWARA_F11
    turn(ENC_KNOB4,1);assert(browse[0]==23);
#else
    turn(ENC_KNOB4,1);assert(browse[0]==22);
#endif
    turn(ENC_KNOB3,-1);assert(browse[0]==SOUND_ROM);
#ifdef SWARA_F11
    turn(ENC_SELECT,-1);assert(browse[0]==13 && xt_number(13)==FACTORY_COUNT && group_index(13)==0);
    turn(ENC_KNOB3,-1);assert(browse[0]==SOUND_ROM-2);
    turn(ENC_SELECT,2);assert(browse[0]==13);
    turn(ENC_KNOB3,1);assert(browse[0]==SOUND_ROM);
    turn(ENC_SELECT,-1);assert(browse[0]==13);
#else
    turn(ENC_SELECT,-1);assert(browse[0]==59);
#endif
    turn(ENC_SELECT,16);assert(browse[0]==SOUND_ROM+15);
    printf("PASS all %d preset positions, Shruthi first, 6 bank jumps and bidirectional wrap\n",SOUND_ROM+SOUNDS);
#else
    assert(!splash_draw(0) && nav.page==LOAD && browse[0]==1);
    turn(ENC_KNOB3,1);assert(browse[0]==12);
    turn(ENC_KNOB3,1);assert(browse[0]==52);
    turn(ENC_KNOB4,1);assert(browse[0]==62);
    turn(ENC_KNOB3,-5);assert(browse[0]==0);
    turn(ENC_SELECT,-1);assert(browse[0]==75);
#endif
    accept();assert(status==10);
    Pattern before=pattern;
    play(62,90);
    unsigned strike=mono.patch.strike;
    int found_cv=0;
    for(int id=1;id<=FACTORY_COUNT;++id){
        const Factory *f=&programs[id-1];
        assert(valid_patch(&f->sound) && valid_tone(f->tone));
        assert(strlen(f->title)<=16 && text_w(&FONT_S,f->title)<=176);
        select_sound(id);
        Sound actual;capture(&actual,&mono.patch,&pair,&filter_patch,patch_name);
        Sound expected_sound=f->sound;
#ifdef SWARA_F11
        if(id==13){
            assert(!strcmp(f->title,"Follow!") && f->sound.res==51 && f->sound.depth_env==32);
            expected_sound.res=30;expected_sound.depth_env=12;
        }
#endif
        assert(loaded_program==id && !memcmp(&actual,&expected_sound,sizeof actual));
        assert(!memcmp(&pair.motion.tone,&f->tone,sizeof f->tone));
        assert(fwrite(&actual,sizeof actual,1,dump)==1);
        assert(fwrite(&pair.motion.tone,sizeof(Tone),1,dump)==1);
        assert(!memcmp(&before,&pattern,sizeof pattern) && !arp_enabled);
        assert(mono.patch.note==62 && mono.patch.gate && mono.patch.strike==strike);
        assert(!filter_patch.on && !host_blob[0][0] && !host_blob[1][0]);
        for(int i=0;i<12;i++){
            Route *r=&pair.motion.mod[i];
            if(source_text[r->source])continue;
            found_cv++;
            slot=i;page_to(MATRIX);turn(ENC_KNOB4,1);
            assert(!r->amount && !sound_dirty && source_label(r->source));
        }
    }
    assert(found_cv);
    stop(62);select_sound(9);
    turn(ENC_PRESETS,1);turn(ENC_KNOB1,1);turn(ENC_SELECT,2);accept();
    assert(loaded_program==9 && arp_enabled && !clk_run && !clk_req &&
           pattern.direction==1 && pattern.octaves==2 && pattern.division==7 &&
           pattern.length==16 && pattern.rhythm==1 && pattern.gate==50);
    arp_enabled=0;pattern=before;
    select_sound(1);page_to(VOICE);turn(ENC_KNOB2,1);
    assert(pair.motion.tone.track==-9 && sound_dirty);
    page_to(FILTER);turn(ENC_KNOB1,1);
    assert(!pair.motion.tone.fine);
    printf("PASS %d ROM loads, held-note continuity, no writes, bank controls, CV preservation, companion arp and dirty edits\n",FACTORY_COUNT);
}
static void legacy(void){
    // Construct F05's 2056 bytes with the old CRC, then reboot and save
    // through the normal API. Never write during scan or sound selection.
    factory_sound(0);
    fm1_ms=4000;
    Library old={0};
    old.magic=0x35464d53u;old.schema=1;old.generation=42;
    capture(&old.patch[3],&mono.patch,&pair,&filter_patch,(Label){"F05"});
    old.song[4]=(Song){{"LEGACY"},pattern};
    uint32_t sum=bank_crc_n(&old,2052);
    memcpy((uint8_t *)&old+2052,&sum,4);
    assert(!blob_save(0,&old,2056));
    uint8_t original[sizeof host_blob[0]];
    memcpy(original,host_blob[0],sizeof original);
    host_blob[0][2059]^=1;scan_library();assert(!bank.generation);
    host_blob[0][2059]^=1;host_blob[0][2061]=1;scan_library();
#ifdef SWARA_F12
    assert(!bank.generation && !test_writes && !users[3].name.text[0]);
#else
    assert(!bank.generation && write_record(0,0,(Label){"BLOCK"})==3);
#endif
    host_blob[0][2061]=0;scan_library();assert(bank.generation==42);
    select_sound(SOUND_ROM+3);
    assert(!strcmp(patch_name.text,"F05") && !pair.motion.tone.track && !pair.motion.tone.fine);
    select_sound(1);
#ifdef SWARA_F12
    assert(save_entry(0,0,(Label){"NEW BASS"},0)==1 && !loaded_program);
    scan_library();assert(!memcmp(original,host_blob[0],sizeof original));
    assert(!active_copy && bank.generation==42 && pages_index[0].generation==1);
#else
    assert(write_record(0,0,(Label){"NEW BASS"})==1 && !loaded_program);
    assert(!memcmp(original,host_blob[0],sizeof original));
    scan_library();assert(active_copy==1 && bank.generation==43);
#endif
    select_sound(3);select_sound(SOUND_ROM);
    assert(!strcmp(patch_name.text,"NEW BASS") && pair.motion.tone.track==-10 && pair.motion.tone.fine==150);
#ifdef SWARA_F12
    assert(save_entry(1,1,(Label){"SECOND"},0)==1);
    scan_library();SoundImage x;
    assert(bank.generation==42 && pages_index[0].generation==2 && read_entry(0,0,&x) && x.tone.fine==150);
#else
    assert(write_record(1,1,(Label){"SECOND"})==1);
    scan_library();assert(bank.generation==44 && bank.tone[0].fine==150);
#endif
    assert(!strcmp(bank.song[4].name.text,"LEGACY") && !strcmp(bank.patch[3].name.text,"F05"));
    Library bad=bank;
    bad.tone[0].track=51;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=bank;bad.tone[0].fine=-257;bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    bad=bank;bad.patch[0].route[5]=(Route){1,11,0};bad.checksum=bank_crc(&bad);assert(!bank_valid(&bad));
    puts("PASS F05 migration, invalid tail, CRC, save and power-cycle simulation, legacy patch and pattern preserved");
}
static void tracking(void){
    unsigned count=0;
    for(unsigned i=0;i<FACTORY_COUNT;i++){
        Tone t=programs[i].tone;
        for(int duo=0;duo<2;duo++)for(int note=0;note<128;note++)for(int c=0;c<256;c++){
            BoardCv v=adjusted_cv(c,217,84,t,note,duo?9:0);
            double track=duo?0:2*(2*((50+t.track)/100.)-1)*(note-64);
            double cv=fmin(255,fmax(0,c+track+t.fine/256.));
            assert(fabs(board_q16(v)/65536.-cv)<=.5/256. && v.resonance==217 && v.vca==84);
            count++;
        }
    }
    printf("PASS %u post-clip CV tests including Duo bypass\n",count);
}
static void audition(FILE *file){
    int32_t buf[512];
    int max=0;
    for(int id=1;id<=FACTORY_COUNT;id++){
        all_off();select_sound(id);filter_patch.on=1;publish();
        int peak=0;
        for(int b=0;b<300;b++){
            if(b==4)play(48,108);
            if(b==72)stop(48);
            if(b==91)play(60,102);
            if(b==164)stop(60);
            publish();memset(buf,0,sizeof buf);app_audio(buf,256);
            assert(!filter_trip);
            for(unsigned k=0;k<512;k+=2){
                int x=buf[k];
                assert(x==buf[k+1] && x>=-20480 && x<=20480);
                if(abs(x)>peak)peak=abs(x);
                int16_t sample=x;
                assert(fwrite(&sample,2,1,file)==1);
            }
        }
        if(peak>max)max=peak;
        printf("XT %02d %-18s peak %d\n",id,programs[id-1].title,peak);
        assert(peak>0);
    }
    printf("PASS %d Classic host renders at 44100 Hz, peak %d\n",FACTORY_COUNT,max);
}
int main(int argc,char **argv){
    assert(argc==3);
    FILE *dump=fopen(argv[2],"wb");assert(dump);
    library_tests(dump);assert(!fclose(dump));
    legacy();tracking();
    FILE *f=fopen(argv[1],"wb");assert(f);
    audition(f);assert(!fclose(f));
    return 0;
}
