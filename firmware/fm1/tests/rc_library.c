/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Exercise confirmed library ownership, legacy pages and all user addresses.
 * The host platform uses RAM sectors; no actual flash is touched. */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void press(unsigned b){controls(1u<<b);}
static void turn(unsigned k,int delta){host_enc[k]=delta;controls(0);}
static void idle_block(void){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);cloud_service();fm1_ms+=6;
}
static void wait_ui(void){
    for(int i=0;i<400 && library_ui_state==2;i++){
        idle_block();library_ui_tick();
    }
    assert(library_ui_state!=2);
}
static void cold_scan(void){
    memset(users,0x55,sizeof users);
    memset(songs,0x55,sizeof songs);
    memset(pages_index,0x55,sizeof pages_index);
    owned_groups=protected_groups=~0u;
    library_ui_close();save_pause=0;
    apply();instrument_boot();setup_boot();scan_library();
    filter_patch.on=0;fm1_ms+=600;
}
static void open_init(void){
    page_to(PANIC);turn(ENC_KNOB4,1);
    assert(library_ui_state==1 && !library_ui_yes);
    screen(1);
    write_ppm_as("build/host/library-confirm.ppm");
}
static void accept_init(void){
    turn(ENC_KNOB1,1);
    assert(library_ui_yes);
    press(BTN_SEL);
    assert(library_ui_state==2);
}
static void to_v5(unsigned sector){
    Sector p;
    memcpy(&p,test_store[sector],sizeof p);
    assert(sector_valid(&p,sector));
    memset(p.page.effects,0,sizeof p.page.effects);
    p.page.version=5;p.crc=bank_crc_n(&p.page,sizeof p.page);
    assert(sector_valid(&p,sector));
    memcpy(test_store[sector],&p,sizeof p);
}
static void no_init(void){
    unsigned w=test_writes,p=prefs_writes,e=prefs_erases;
    assert(!library_conflicts() && !setup_needs_init());
    page_to(PANIC);turn(ENC_KNOB4,1);
    assert(!library_ui_state && !save_pause);
    turn(ENC_SELECT,1);assert(nav.page==TIMING);
    page_to(HOME);fm1_ms+=600;
    assert(test_writes==w && prefs_writes==p && prefs_erases==e);
}
static void transparent(void){
    unsigned w=test_writes;
    SoundImage x;SequenceImage seq;
    no_init();
    assert(read_entry(0,15,&x) && !strcmp(x.patch.name.text,"OLD SOUND"));
    assert(read_entry(1,7,&seq) && !strcmp(seq.song.name.text,"OLD SEQ"));
    assert(save_entry(0,0,(Label){"KEEP V5"},1)==1);
    to_v5(0);cold_scan();no_init();
    assert(!owned_groups && initialize_group(0)==1 && test_writes==w+1);
    assert(read_entry(0,0,&x) && x.linked && !strcmp(x.patch.name.text,"KEEP V5"));
    assert(save_entry(1,4,(Label){"KEEP V7"},0)==1);
    cold_scan();no_init();
    assert(owned_groups==2 && test_writes==w+2);
    // An unreadable pair calls for a retry, even during unrelated reclamation.
    test_read_failure=9;cold_scan();no_init();
    assert(unreadable_groups==16 && group_needs_init(0,32));
    memset(test_store[6],0x57,4096);cold_scan();
    assert(library_conflicts()==8 && protected_groups==24);
    assert(save_entry(0,24,(Label){"BLOCKED"},0)==3 && test_writes==w+2);
    assert(save_entry(0,64,(Label){"ALLOWED"},0)==1);
    static uint8_t before[sizeof test_store];
    memcpy(before,test_store,sizeof before);
    open_init();accept_init();wait_ui();
    assert(!status && test_writes==w+4 && !prefs_writes && !prefs_erases);
    for(unsigned i=0;i<32;i++)if(i!=6)assert(!memcmp(before+4096*i,test_store[i],4096));
    assert(!library_conflicts() && unreadable_groups==16);
    test_read_failure=0;
    page_to(SAVE);kind=0;destination[0]=32;fm1_ms+=600;press(BTN_SEL);
    assert(!unreadable_groups && !save_pending && !overwrite && test_writes==w+4);
    cold_scan();no_init();
    assert(read_entry(0,0,&x) && !strcmp(x.patch.name.text,"KEEP V5"));
    assert(read_entry(1,4,&seq) && !strcmp(seq.song.name.text,"KEEP V7"));
    assert(read_entry(0,15,&x) && !strcmp(x.patch.name.text,"OLD SOUND"));
    assert(read_entry(1,7,&seq) && !strcmp(seq.song.name.text,"OLD SEQ"));
    assert(save_entry(1,12,(Label){"REPAIRED"},0)==1);
    memset(test_store,255,sizeof test_store);cold_scan();
    puts("PASS legacy, v5, v7, retry-only I/O error, isolated confirmed repair, 31 other sectors and GLOBAL untouched");
}
static void initialize_fixture(void){
    // Retain a v5 sound with an attached sequence and an independent pattern.
    mono.patch.timbre=31;pattern.swing=52;
    assert(save_entry(0,0,(Label){"KEEP"},1)==1);
    pattern.swing=73;assert(save_entry(1,0,(Label){"SEQ KEEP"},0)==1);
    to_v5(0);to_v5(1);
    SoundImage keep;SequenceImage seq;
    assert(read_entry(0,0,&keep) && read_entry(1,0,&seq));
    for(unsigned i=2;i<32;i++)memset(test_store[i],(int)(33+i),4096);
    // The newest valid v5 page in group zero must be retained even with
    // incompatible data in its inactive sector.
    memset(test_store[0],0x56,4096);
    cold_scan();
    assert(protected_groups==0xffffu && !owned_groups);
    unsigned before=test_writes;
    assert(save_entry(0,0,(Label){"REFUSE"},0)==3 && test_writes==before);
    assert(save_entry(0,8,(Label){"FOREIGN"},0)==3);
    for(unsigned i=2;i<32;i++)assert(test_store[i][1024]==33+i);
    unsigned writes=test_writes;
    open_init();press(BTN_SEL);
    assert(test_writes==writes && library_ui_state==1);
    press(BTN_HOME);assert(!library_ui_state && test_writes==writes);
    open_init();turn(ENC_KNOB1,1);turn(ENC_KNOB1,-1);press(BTN_SEL);
    assert(test_writes==writes && library_ui_state==1);
    press(BTN_HOME);
    // Start authorized reclamation, interrupt after several groups.
    open_init();accept_init();
    for(unsigned i=0;i<160 && library_ui_next<3;i++){idle_block();library_ui_tick();}
    assert(library_ui_next==3 && library_ui_state==2);
    test_failure=2;wait_ui();assert(status==4);test_failure=0;
    cold_scan();assert((owned_groups&7)==7 && (owned_groups&8)==0);
    SoundImage actual;SequenceImage actual_seq;
    assert(read_entry(0,0,&actual) && !memcmp(&actual,&keep,sizeof keep));
    assert(read_entry(1,0,&actual_seq) && !memcmp(&actual_seq,&seq,sizeof seq));
    // A real read failure must never allow erasing a sector.
    test_read_failure=9;writes=test_writes;
    open_init();accept_init();wait_ui();
    assert(status==4 && test_writes==writes+2); // Group 3 repaired; group 4 refused.
    test_read_failure=0;cold_scan();
    assert((owned_groups&15)==15 && (protected_groups&16));
    open_init();accept_init();wait_ui();assert(status==13);
    cold_scan();
    assert(owned_groups==0xffffu && !protected_groups && !library_conflicts());
    assert(read_entry(0,0,&actual) && !memcmp(&actual,&keep,sizeof keep));
    assert(read_entry(1,0,&actual_seq) && !memcmp(&actual_seq,&seq,sizeof seq));
    assert(read_entry(0,15,&actual) && !strcmp(actual.patch.name.text,"OLD SOUND"));
    assert(read_entry(1,7,&actual_seq) && !strcmp(actual_seq.song.name.text,"OLD SEQ"));
    writes=test_writes;
    no_init();assert(initialize_group(0)==1 && test_writes==writes);
    page_to(PANIC);
    screen(1);write_ppm_as("build/host/library-ready.ppm");
    puts("PASS explicit backup confirmation, foreign pairs, preserved v5 sound/sequence, interrupted initialization, unreadable sector refusal, resumed all 16 groups and idempotence");
}
static void faults(void){
    unsigned n=9;
    for(unsigned phase=1;phase<=5;phase++){
        assert(save_entry(0,n,(Label){"GOOD"},1)==1);
        unsigned g=n/8,src=2*g+((pages_index[g].generation-1)&1);
        uint8_t prior[4096];memcpy(prior,test_store[src],sizeof prior);
        test_failure=phase;
        unsigned before=test_writes;
        assert(save_entry(0,n,(Label){"CUT"},0)==(phase==5?1:4));
        assert(test_writes==before+1);
        test_failure=0;cold_scan();
        assert(!memcmp(prior,test_store[src],sizeof prior) && !group_needs_init(0,n));
        SoundImage x;assert(read_entry(0,n,&x));
        if(phase==5)assert(!strcmp(x.patch.name.text,"CUT"));
        else assert(!strcmp(x.patch.name.text,"GOOD") && x.linked);
        assert(save_entry(0,n,(Label){"RETRY"},1)==1);
    }
    unsigned g=n/8,src=2*g+((pages_index[g].generation-1)&1);
    Sector wire;memcpy(&wire,test_store[src],sizeof wire);
    for(unsigned i=0;i<sizeof wire;i++){
        ((uint8_t*)&wire)[i]^=1;assert(!sector_valid(&wire,src));((uint8_t*)&wire)[i]^=1;
    }
    // CRC-correct but invalid record contents must still fail validation.
    wire.page.sounds[n%8].fx.program=99;wire.crc=bank_crc_n(&wire.page,sizeof wire.page);
    assert(!sector_valid(&wire,src));
    // A corrupt active sector falls back to the older page and can be saved again.
    test_store[src][99]^=1;cold_scan();
    assert(!group_needs_init(0,n) && save_entry(0,n,(Label){"RECOVER"},1)==1);
    unsigned writes=test_writes;
    test_read_failure=2*g+1;
    assert(save_entry(0,n,(Label){"READ FAIL"},0)==4 && test_writes==writes);
    test_read_failure=0;
    assert(save_entry(0,n,(Label){"READ OK"},0)==1);
    writes=test_writes;
    SoundImage x;
    assert(save_entry(0,128,(Label){"BAD"},0)==4 && save_entry(1,64,(Label){"BAD"},0)==4);
    assert(!read_entry(0,128,&x) && test_writes==writes);
    puts("PASS five interrupted save/acknowledgement cases, 4096 byte corruptions, semantic check, fallback, immediate retry, range rejection");
}
static void blank_torn(void){
    unsigned g=15;
    memset(test_store+2*g,255,2*4096);
    cold_scan();
    assert(!group_needs_init(0,127) && !library_conflicts());
    test_failure=2;assert(save_entry(0,127,(Label){"FIRST"},0)==4);
    test_failure=0;cold_scan();
    assert(!group_needs_init(0,127) && !library_conflicts());
    assert(save_entry(0,127,(Label){"RETRY"},0)==1);
    puts("PASS first-save interruption on previously blank group");
}
static void rc1_migration(void){
    // RC1 used exactly these offsets and required the extension to be zero.
    const unsigned g=8,i=2*g;
    pair.motion.fx=(FxPatch){FX_FB,73,56,1};
    assert(save_entry(0,8*g,(Label){"RC1"},1)==1);
    unsigned dst=i+((pages_index[g].generation-1)&1u);
    Sector v6;memcpy(&v6,test_store[dst],sizeof v6);
    memset(v6.page.effects,0,sizeof v6.page.effects);
    v6.page.version=6;v6.crc=bank_crc_n(&v6.page,sizeof v6.page);
    assert(sector_valid(&v6,dst));
    memcpy(test_store[dst],&v6,sizeof v6);
    cold_scan();no_init();fx_lock=0;delay_legacy=1;space=(CloudPatch){44,77,32,1};
    assert(load_sound(SOUND_ROM+8*g,1)==5);
    assert(pair.motion.fx.program==FX_FB && pair.motion.fx.on && pair.motion.fx.x==73 && pair.motion.fx.y==56);
    assert(!space.on && space.mix==44 && delay_legacy);
    assert(save_entry(0,8*g+1,(Label){"RC2"},0)==1);
    cold_scan();
    assert(!memcmp(&v6,test_store[dst],sizeof v6));
    assert(!user_effects[8*g].mode && user_effects[8*g+1].mode==MODE_LEGACY);
    assert(load_sound(SOUND_ROM+8*g,1)==5 && pair.motion.fx.x==73);
    puts("PASS v6 migration preserves previous slot, embedded pattern and original board state");
}
static void full_capacity(void){
    SoundImage x;SequenceImage seq;
    for(unsigned pass=0;pass<2;pass++){
        for(unsigned n=0;n<128;n++){
            mono.patch.timbre=(uint8_t)(pass?127-n:n);
            pair.motion.fx=(FxPatch){1+n%16,n,n%64,(pass+n)%2};
            delay_legacy=(n/2+pass)%2;
            space=(CloudPatch){127-n,n,pass?42:99,0};
            pattern.swing=(uint8_t)(pass?n:127-n);
            assert(save_entry(0,n,(pass?(Label){"UPDATED"}:(Label){"FIRST"}),n%2)==1);
        }
        for(unsigned n=0;n<64;n++){
            pattern.swing=(uint8_t)(pass?127-n:n);
            assert(save_entry(1,n,(pass?(Label){"SEQ NEW"}:(Label){"SEQ OLD"}),0)==1);
        }
        cold_scan();assert(owned_groups==0xffffu && !protected_groups);
        seq_lock=0;fx_lock=0;
        for(unsigned n=0;n<128;n++){
            assert(read_entry(0,n,&x) && x.patch.tmb[0]==(pass?127-n:n) && x.linked==n%2);
            assert(!strcmp(x.patch.name.text,pass?"UPDATED":"FIRST"));
            if(n%2)assert(x.sequence.song.data.swing==(pass?n:127-n));
            assert(load_sound(SOUND_ROM+n,1)==5 && mono.patch.timbre==(pass?127-n:n));
            assert(pair.motion.fx.program==1+n%16 && pair.motion.fx.on==(pass+n)%2);
            assert(pair.motion.fx.x==n && pair.motion.fx.y==n%64 && delay_legacy==(n/2+pass)%2);
            assert(!space.on && space.mix==127-n && space.decay==n && space.damp==(pass?42:99));
            if(n%2)assert(pattern.swing==(pass?n:127-n));
        }
        for(unsigned n=0;n<64;n++){
            assert(read_entry(1,n,&seq) && seq.song.data.swing==(pass?127-n:n));
            assert(!strcmp(seq.song.name.text,pass?"SEQ NEW":"SEQ OLD"));
            assert(load_sequence(SEQ_ROM+n)==5 && pattern.swing==(pass?127-n:n));
        }
        fm1_ms+=600;filter_patch.on=0;
        printf("PASS pass %u: each of 128 sounds and 64 sequences saved, cold-scanned and recalled\n",pass+1);
    }
}
static void wrap_generation(void){
    unsigned g=14;
    Sector wire;
    memcpy(&wire,test_store[2*g+((pages_index[g].generation-1)&1)],sizeof wire);
    for(unsigned side=0;side<2;side++){
        wire.page.side=side;wire.page.generation=UINT32_MAX-side;
        wire.crc=bank_crc_n(&wire.page,sizeof wire.page);
        assert(sector_valid(&wire,2*g+side));
        memcpy(test_store[2*g+side],&wire,sizeof wire);
    }
    cold_scan();assert(pages_index[g].generation==UINT32_MAX);
    assert(save_entry(0,8*g,(Label){"WRAP"},1)==1);
    cold_scan();assert(pages_index[g].generation==2);
    SoundImage x;assert(read_entry(0,8*g,&x) && !strcmp(x.patch.name.text,"WRAP"));
    puts("PASS generation wrap keeps alternate-sector journal writable");
}
static void ownership(void){
    const unsigned g=15,i=30;
    uint8_t *raw=test_store[i+1];
    memset(test_store+i,255,8192);
    cold_scan();
    unsigned w=test_writes;
    assert(initialize_group(g)==1 && test_writes==w);
    memset(test_store[i],0x57,4096);cold_scan();
    assert(library_conflicts()==(1u<<g));
    open_init();press(BTN_HOME);fm1_ms+=600;
    test_failure=5;
    assert(initialize_group(g)==1 && test_writes==w+1);
    assert(save_entry(1,63,(Label){"ACK"},0)==1 && test_writes==w+2);
    test_failure=0;
    Sector wire;memcpy(&wire,raw,4096);memset(raw,255,4096);
    memcpy(raw+12,&wire.page,16);
    cold_scan();assert(group_needs_init(1,63));
    assert(save_entry(1,63,(Label){"NO"},0)==3 && test_writes==w+2);
    assert(!memcmp(raw+12,&wire.page,16));
    memcpy(raw+12,&wire.page,sizeof wire.page);
    cold_scan();assert(!group_needs_init(1,63));
    memcpy(raw,&wire,4096);test_read_once=i+1;cold_scan();
    assert(!group_needs_init(1,63));
    test_failure=6;
    assert(save_entry(1,63,(Label){"ERASE"},0)==4);
    test_failure=0;cold_scan();
    SequenceImage x;
    assert(read_entry(1,63,&x) && !strcmp(x.song.name.text,"ACK"));
    assert(group_needs_init(1,63) && initialize_group(g)==1);
    uint8_t ff=255,zero[2]={0};
    assert(!nor_program(raw,0,&ff,1) && !nor_program(raw,255,zero,2));
    puts("PASS independent sector evidence, old headerless records, ACK init/sequence, transient read, partial erase, NOR boundaries");
}
int main(void){
    apply();instrument_boot();setup_boot();scan_library();filter_patch.on=0;fm1_ms=2000;
    no_init();assert(!test_writes && !prefs_writes && !prefs_erases);
    assert(initialize_setup()==1 && !prefs_writes && !prefs_erases);
    puts("PASS blank boot and SYSTEM navigation without initialization or writes");
    Library old={.magic=0x35464d53u,.schema=4,.generation=42};
    capture(&old.patch[15],&mono.patch,&pair,&filter_patch,(Label){"OLD SOUND"});
    old.song[7]=(Song){{"OLD SEQ"},pattern};old.pitch[7].play=1;
    old.tone[15]=(Tone){85,11,0};old.fx[15]=(FxPatch){2,65,21,1};
    old.checksum=bank_crc(&old);assert(!blob_save(0,&old,sizeof old));
    scan_library();
    assert(save_idle());
    store_owned=1;
    assert(!rescan_group(0) && initialize_group(0)==2 &&
           save_entry(0,0,(Label){"NESTED"},0)==2 && !test_writes);
    store_owned=0;
    test_usb_active=1;
    assert(save_reason()==SAVE_USB && save_entry(0,0,(Label){"USB"},0)==2);
    assert(initialize_group(0)==2 && store_setup()==2 && !test_writes && !prefs_writes);
    test_usb_active=0;
    uint32_t previous_ms=fm1_ms;
    splash_start=fm1_ms;splash_active=1;splash_moved=0;
    assert(splash_draw(1));write_ppm_as("build/host/rc-splash.ppm");
    splash_active=0;fm1_ms=previous_ms;
    uint8_t legacy[sizeof host_blob];memcpy(legacy,host_blob,sizeof legacy);
    transparent();initialize_fixture();
    faults();blank_torn();rc1_migration();full_capacity();wrap_generation();ownership();
    memset(test_store,255,sizeof test_store);cold_scan();no_init();
    unsigned base=test_writes;
    full_capacity();
    assert(test_writes==base+2*(SOUNDS+SONGS));
    puts("PASS blank pages to full capacity, one transaction per requested save");
    assert(!memcmp(legacy,host_blob,sizeof legacy));
    puts("PASS all user slots overwritten and recalled, legacy flash left unchanged");
    return 0;
}
