/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#define main simulator_main
#include "swara.c"
#undef main
#include <assert.h>
#include "board_modes.h"

#define MQ 64u
#define RING_PUBLISH() ((void)0)
static uint32_t mi_w,mi_r,midi_in_q[MQ];
static struct { unsigned sx_on,rx_bad; } usb;
static void sysex_byte(uint8_t b){(void)b;}
#include "wire.inc"

static void packet(unsigned st,unsigned n,unsigned v){
    midi_in_event((st>>4)|(st<<8)|(n<<16)|(v<<24));
}
static void jack(unsigned st,unsigned n,unsigned v){
    um_byte(st);um_byte(n);um_byte(v);
}
static void drain(int lcd){
    uint8_t st,n,v;
    int src;
    while((src=wire_get(&st,&n,&v))){
        assert(mq_w-mq_r<64);
        uint8_t *p=mq[mq_w++%64];
        p[0]=st;p[1]=n;p[2]=v;p[3]=src;
    }
    midi_poll(lcd);
}
static void press(unsigned id){controls(1u<<id);}
static void block(void){
    int32_t pcm[512]={0};
    publish();app_audio(pcm,256);cloud_service();
    fm1_ms=1000+(uint32_t)((uint64_t)clk_frames*10/441);
    clock_poll();
}
static void ports(void){
    // Bad CIN, either invalid data byte and note zero must own nothing.
    midi_in_event(0x643c9008);packet(0x90,128,64);packet(0x90,60,128);
    packet(0x90,0,100);drain(0);
    assert(usb.rx_bad==3 && !any_midi() && !mono.count);
    midi_ch=16;
    packet(0x90,60,120);jack(0x9e,61,100);drain(0);assert(!mono.count);
    midi_in_event(0x643c9f19); // host cable 1 is still USB
    um_byte(0x9f);um_byte(60);um_byte(0xf8);um_byte(74);
    um_byte(62);um_byte(80);drain(0);
    assert(mono.count==2 && mono.patch.note==62 && incoming[60]==0x80008000u);
    assert(clk_source==2 && !clk_run && !clk_req);
    um_byte(62);um_byte(0);um_byte(60);um_byte(0);drain(0);
    assert(mono.count==1 && mono.patch.note==60 && incoming[60]==0x8000);
    packet(0xcf,2,0);packet(0x8f,60,64);drain(1);
    assert(!mono.count && !mk_back[3]);
    um_byte(0xf0);um_byte(64);um_byte(70);um_byte(0xf7);um_byte(64);um_byte(70);
    drain(0);assert(!mono.count);
    clock_set_sync(1);midi_ch=0;
    packet(0xb0,1,93);packet(0xb0,7,82);packet(0xd0,122,0);
    packet(0xe0,0,0);jack(0xb1,16,81);drain(0);
    assert(midi_mod==93 && midi_vol==82 && midi_bend==-8192);
    assert(pair.motion.pressure==244 && pair.motion.cc[0]==162);
    jack(0xe1,127,127);drain(1);assert(midi_bend==8191);
    packet(0xe0,0,64);packet(0xb0,1,0);packet(0xb0,7,127);drain(0);
    packet(0xb0,64,127);packet(0x90,54,80);packet(0x90,54,0);
    jack(0xb1,64,127);packet(0xb0,64,0);drain(0);
    assert(midi_sustain && mono.count==1);
    jack(0xb1,64,0);drain(1);assert(!mono.count && !midi_sustain);
    jack(0x91,65,56);packet(0xb0,64,127);packet(0x90,62,70);
    packet(0xb0,123,0);drain(0);
    assert(!midi_sustain && mono.count==1 && mono.patch.note==65);
    jack(0xb1,120,0);drain(0);assert(!mono.count);
    packet(0x90,66,100);jack(0x90,67,90);drain(0);
    for(unsigned i=0;i<MQ;i++)jack(0xb0,17,i);
    jack(0x80,67,0);assert(trs_lost && um.drops==1);
    drain(0);assert(!trs_lost && mono.count==1 && mono.patch.note==66);
    jack(0x90,67,90);drain(0);assert(mono.count==2);
    clear_all();clock_set_sync(0);
    puts("PASS USB and TRS parser, channel 16/Omni, ownership, zero velocity, note zero, running status, interleaved F8, malformed packets, SysEx boundary, LCD release, sustain, CC, pressure, bend and ring overflow");
}
#ifdef SWARA_F12
#include "f12_midi.h"
static unsigned generation(void){return pages_index[0].generation;}
#ifdef SWARA_F12_RC
static void finish_request(void){
    for(int i=0;i<30000 && save_pending;i++){block();save_tick();}
    assert(!save_pending && !save_pause && status==1);
}
static void answer_no(void){
    host_enc[ENC_KNOB2]=-1;controls(0);assert(sequence_answer==1);
    press(BTN_SEL);
}
#else
static void answer_no(void){
    press(BTN_SEL);assert(sequence_prompt && !sequence_answer);
    host_enc[ENC_SELECT]=-1;controls(0);press(BTN_SEL);
}
#endif
#else
static unsigned generation(void){return bank.generation;}
static void answer_no(void){press(BTN_SEL);}
#endif
static void storage(void){
    block();assert(classic_running && !generation());
#ifdef SWARA_F12_RC
    press(BTN_SAVE);assert(!save_pause && !save_idle());
    answer_no();assert(save_pending && !generation());
    finish_request();assert(generation()==1);
#else
    press(BTN_SAVE);assert(save_pause && !save_idle());
    press(BTN_SEL);assert(status==2 && !generation());
    block();assert(!classic_running && filter_patch.on && save_idle());
    answer_no();assert(status==1 && generation()==1 && !save_pause);
#endif
    block();assert(classic_running);
    press(BTN_SAVE);block();answer_no();assert(overwrite);
    press(BTN_HOME);block();assert(generation()==1 && !save_pause && classic_running);
    press(BTN_SAVE);block();
    mq[mq_w%64][0]=0x90;mq[mq_w%64][1]=61;mq[mq_w%64][2]=82;mq[mq_w++%64][3]=1;
    assert(save_reason()==SAVE_MIDI);press(BTN_SEL);
#ifdef SWARA_F12_RC
    assert(overwrite && !save_pending);press(BTN_SEL);save_tick();
    assert(save_pending && !save_pause);
#else
    assert(!overwrite);
#endif
    drain(1);block();assert(!save_pause && save_reason()==SAVE_KEYS && classic_running);
    packet(0xb0,64,127);packet(0x80,61,0);drain(0);
    assert(save_reason()==SAVE_PEDAL);press(BTN_SAVE);assert(generation()==1);
    packet(0xb0,64,0);drain(0);press(BTN_HOME);
    packet(0xf8,0,0);assert(save_reason()==SAVE_CLOCK);
    packet(0xfa,0,0);assert(save_reason()==SAVE_STOP);
    clock_set_sync(1);block();
#ifdef SWARA_F12_RC
    packet(0xf8,0,0);assert(!clk_source && storage_reason()==SAVE_MIDI);
    for(int i=0;i<100;i++)block();
    um_byte(0x90);assert(storage_reason()==SAVE_MIDI);um_byte(0xF7);
    for(int i=0;i<100;i++)block();
    um_byte(0xfe);assert(storage_reason()!=SAVE_MIDI);
    midi_in_event(0x00f7f006u);assert(storage_reason()==SAVE_MIDI);
#endif
    clock_set_sync(0);
#ifdef SWARA_F12_RC
    for(int i=0;i<100;i++)block();
#endif
    loop_status=LOOP_HELD;assert(save_reason()==SAVE_LOOP);loop_status=0;
    cloud_trip=1;assert(save_reason()==SAVE_LIMIT);cloud_trip=0;
    space.on=1;TEST_BOARD_MODE(1);pair.motion.fx=(FxPatch){8,47,35,1};
    filter_patch.cut=172;play(53,99);
    for(int i=0;i<18;i++)block();
    stop(53);block();assert(cloud_busy && fx_busy);
    press(BTN_SAVE);assert(save_reason()==SAVE_TAIL && !save_pause);
#ifdef SWARA_F12_RC
    answer_no();assert(overwrite && !save_pause && generation()==1);
    press(BTN_SEL);assert(save_pending && !save_pause);
    unsigned muted=0;
    for(int i=0;i<30000 && save_pending;i++){
        block();save_tick();
        if(save_pending==2){
            assert(save_idle() && !cloud_busy && !fx_busy && !classic_running);
            assert(!slots[current].pair.motion.fx.on && space.on && pair.motion.fx.on && TEST_FINE_SELECTED);
            muted=1;
        }
    }
    assert(muted && status==1 && generation()==2 && !save_pending);
#else
    press(BTN_SEL);assert(save_pause && generation()==1 && !overwrite);
    block();assert(save_idle() && !cloud_busy && !fx_busy && !classic_running);
    assert(!slots[current].pair.motion.fx.on && space.on && pair.motion.fx.on && TEST_FINE_SELECTED);
    answer_no();assert(overwrite && generation()==1);
    press(BTN_SEL);assert(status==1 && generation()==2);
#endif
    block();assert(classic_running && space.on && cloud_busy && TEST_FINE_SELECTED);
    scan_library();
#ifdef SWARA_F12
    SoundImage image;assert(read_entry(0,0,&image));
    assert(generation()==2 && image.patch.cut==172);
    assert(image.fx.program==8 && image.fx.on && image.fx.x==47 && image.fx.y==35);
#else
    assert(generation()==2 && bank.patch[0].cut==172);
    assert(bank.fx[0].program==8 && bank.fx[0].on && bank.fx[0].x==47 && bank.fx[0].y==35);
#endif
    page_to(LOAD);kind=0;browse[0]=SOUND_ROM;press(BTN_SEL);
#ifdef SWARA_F12_RC
    assert(space.on && filter_patch.on && pair.motion.fx.on);
    space.on=0;
#else
    assert(!space.on && filter_patch.on && pair.motion.fx.on);
#endif
#ifdef SWARA_F12_LIVE
    block();block();
    assert(TEST_FINE_ACTIVE && fx.unit.program==FX_DUB && !cloud_busy);
#else
    assert(!TEST_FINE_SELECTED);
#endif
    pair.motion.fx.on=0;clear_all();block();page_to(STEPS);press(BTN_SAVE);
    block();press(BTN_SEL);
#ifdef SWARA_F12_RC
    finish_request();
#endif
    assert(status==1 && generation()==3);
    page_to(GLOBAL);press(BTN_SAVE);block();assert(kind==2);
#ifdef SWARA_F12_RC
    press(BTN_SEL);finish_request();assert(status==1 && prefs_log.generation && generation()==3);
#else
    press(BTN_SEL);assert(status==1 && host_set[0] && generation()==3);
#endif
#ifdef SWARA_F12_RC
    puts("PASS Classic SAVE cancellation, MIDI, sustain, transport, wet trip, natural tail, captured FX, sound/sequence/setup readback");
#else
    puts("PASS Classic SAVE acknowledgment, cancel, overwrite, pending input, pedal, clock, held loop, wet trip, explicit tail stop, FX settings, sound/sequence/setup readback in RAM");
#endif
}
static void save_factory(void){
    for(unsigned i=0;i<FACTORY_COUNT;i++){
        page_to(LOAD);kind=0;browse[0]=i+1;press(BTN_SEL);
        assert(nav.page==HOME && loaded_program==i+1);
        block();press(BTN_SAVE);block();
#ifndef SWARA_F12_RC
        assert(save_idle());
#else
        assert(!save_pause);
#endif
        unsigned gen=generation();
        answer_no();assert(overwrite && generation()==gen);
        press(BTN_SEL);
#ifdef SWARA_F12_RC
        finish_request();
#endif
        assert(status==1);
        scan_library();
#ifdef SWARA_F12
        SoundImage image;assert(read_entry(0,0,&image));
        assert(generation()==gen+1 && image_valid(&image));
        Sound stored=image.patch;Tone tone=image.tone;
#else
        assert(generation()==gen+1 && bank_valid(&bank));
        Sound stored=bank.patch[0];Tone tone=bank.tone[0];
#endif
        stored.name=programs[i].sound.name; // editor pads short names
        Sound expected=programs[i].sound;
#ifdef SWARA_F11
        if(i==12){expected.res=30;expected.depth_env=12;}
#endif
        assert(same_bytes(&stored,&expected,sizeof stored));
        assert(same_bytes(&tone,&programs[i].tone,sizeof(Tone)));
    }
    factory_sound(0);
    printf("PASS all %d factory sounds through Classic SAVE, overwrite, RAM rescan, oscillator, filter, modulation and tone\n",FACTORY_COUNT);
}
// Exercise the real 12-byte device header, CRC and write order, including
// failed writes. All storage is simulated. Never access a physical device.
static uint8_t sectors[2][4096];
static int flash_ok=1;
static unsigned failure,operation;
static void fm1_wdt_feed(void){}
static int st_read(uint32_t off,void *dst,uint32_t n){
    uint32_t pos=off-BLOBS_AT;
    assert(pos<sizeof sectors && n<=4096-pos%4096);
    memcpy(dst,&sectors[pos/4096][pos%4096],n);return 0;
}
static int fl_erase4k(uint32_t at,uint32_t *took){
    assert(at==BLOBS_AT || at==BLOBS_AT+4096);*took=0;
    assert(!operation);
    if(++operation==failure)return -1;
    memset(sectors[(at-BLOBS_AT)/4096],255,4096);return 0;
}
static int fl_write(uint32_t at,const void *p,uint32_t n){
    unsigned pos=at-BLOBS_AT;
    assert(pos<sizeof sectors && n<=4096-pos%4096);
    assert((operation==1 && pos%4096==12 && n==sizeof(Library)) ||
           (operation==2 && !(pos%4096) && n==12));
    if(++operation==failure)return -1;
    memcpy(&sectors[pos/4096][pos%4096],p,n);return 0;
}
#define blob_save device_save
#define blob_load device_load
#define settings_save device_settings_save
#define settings_load device_settings_load
#include "sector.inc"
#undef settings_load
#undef settings_save
#undef blob_load
#undef blob_save
static void sectors_test(void){
    Library b;
    memset(sectors,255,sizeof sectors);
    assert(device_load(0,&b,sizeof b));
    assert(!device_save(0,&bank,sizeof bank) && operation==3);
    for(failure=1;failure<=3;failure++){
        operation=0;
        assert(device_save(1,&bank,sizeof bank) && device_load(1,&b,sizeof b));
        assert(!device_load(0,&b,sizeof b) && bank_valid(&b));
        assert(same_bytes(&b,&bank,sizeof bank));
    }
    failure=operation=0;
    assert(!device_save(1,&bank,sizeof bank) && !device_load(1,&b,sizeof b));
    for(unsigned i=0;i<sizeof bank+12;i++){
        sectors[1][i]^=1;assert(device_load(1,&b,sizeof b));sectors[1][i]^=1;
    }
    assert(!device_load(1,&b,sizeof b) && bank_valid(&b));
    puts("PASS simulated target sectors, erase/payload/header faults, intact older copy, 2996 single-byte corruptions rejected");
}
static void timing(void){
    filter_patch.on=0;pattern=(Pattern)INIT_PATTERN;clear_all();block();
    packet(0xfa,0,0);block();um_byte(0xfc);um_byte(0xf8);block();
    assert(clk_run && clk_ext_lock && clk_source==1 && !clk_ext_cnt);
    packet(0xf8,0,0);for(int i=0;i<180;i++)block();
    assert(!clk_run && !clk_ext_lock && !clk_source && playhead==255);
    clock_set_sync(1);um_byte(0xfa);packet(0xf8,0,0);block();
    assert(!clk_source && !clk_run);clock_set_sync(0);
    for(int i=0;i<25;i++){
        um_byte(0xf8);for(int k=0;k<4;k++)block();
    }
    assert(clk_ext_quarter==24576 && !clk_run);
    arp_enabled=1;jack(0x90,55,80);drain(0);block();assert(clk_run && player.note==55);
    jack(0x80,55,0);drain(0);block();assert(!clk_run);
    packet(0xfb,0,0);block();assert(clk_source==1 && clk_run);
    packet(0xfc,0,0);block();assert(!clk_run);arp_enabled=0;
    unsigned checks=0;
    for(int bpm=40;bpm<=240;bpm+=20){
        clock_set_sync(1);block();clock_set_sync(0);
        unsigned origin=clk_frames;
        if(bpm%40)um_byte(0xfa);else packet(0xfa,0,0);
        for(unsigned i=0;i<192;i++){
            unsigned at=(unsigned)((uint64_t)i*60*44100/(24*bpm));
            while(clk_frames-origin<at)block();
            um_byte(0xf8);packet(0xf8,0,0);block();
            assert(clk_ext_cnt==i+1 && playhead==((i/6)&15));++checks;
        }
        if(bpm%40)um_byte(0xfc);else packet(0xfc,0,0);
        block();assert(!clk_run && playhead==255 && !generated.patch.gate);
    }
    // A USB transfer can contain Start and more than one clock.
    // The second pulse must not silently become the origin.
    packet(0xfa,0,0);packet(0xf8,0,0);packet(0xf8,0,0);block();
    for(unsigned i=2;i<=6;++i){
        packet(0xf8,0,0);block();assert(playhead==i/6);
    }
    packet(0xfc,0,0);block();
    const unsigned clocks[]={96,48,32,24,16,12,8,6,4,3,2,1};
    for(unsigned d=0;d<12;d++){
        pattern.division=d;um_byte(0xfb);
        for(unsigned i=0;i<=clocks[d]*2;i++){
            um_byte(0xf8);block();
            assert(playhead==i/clocks[d]);
            // Alternate tempi inside a phrase and omit one expected pulse.
            unsigned wait=i%2?2:5;
            for(unsigned k=0;k<wait;k++){block();assert(playhead==i/clocks[d]);}
        }
        um_byte(0xfc);block();assert(!clk_run);
    }
    pattern.division=7;pattern.swing=127;
    for(unsigned g=0;g<6;g++){
        pattern.groove=g;um_byte(0xfa);
        for(unsigned i=0;i<96;i++){
            um_byte(0xf8);
            for(unsigned k=0;k<4;k++)block();
        }
        // Exactly at the bar line, before the next downbeat. Checking
        // four buffers later could already include a short swung pulse.
        assert(playhead==15 && !player.tick && external_due==96u*1024u);
        um_byte(0xf8);block();
        assert(playhead==0 && player.tick==1 && external_due>96u*1024u && external_due<98u*1024u);
        um_byte(0xfc);block();
    }
    printf("PASS %u pulse positions over 40..240 BPM, batched USB Start, competing clocks, short dropout, clock-only arp, Internal, Start/Continue/Stop, all 12 divisions and six groove cycles\n",checks);
}
int main(void){
    apply();instrument_boot();scan_library();
#ifdef SWARA_F12_RC
    setup_boot();
#endif
    ports();storage();save_factory();
#ifdef SWARA_F12
    program_tests();
    // The F12 writer never touches the rollback library. Supply this
    // old-sector driver test with its own complete schema-4 RAM record.
    bank.magic=0x35464d53u;bank.schema=4;bank.generation=1;bank.checksum=bank_crc(&bank);
#endif
    sectors_test();timing();
}
