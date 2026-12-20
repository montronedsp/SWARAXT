/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * One pair of 4 KiB sectors per eight sounds and four independent songs.
 * Preserve the old library as a read-only overlay. No migration writes. */
#pragma once
enum { GROUPS=16, SOUNDS=128, SONGS=64, PAGE_MAGIC=0x354A5753u };
typedef struct {
    PitchLane pitch;
    Song song;
    uint8_t tempo,reserved[2];
} SequenceImage;
typedef struct {
    SequenceImage sequence;
    Tone tone;
    FxPatch fx;
    Sound patch;
    uint8_t linked,reserved[2];
} SoundImage;
typedef struct {
    uint32_t version,group,side,generation;
    SoundImage sounds[8];
    SequenceImage songs[4];
    uint8_t reserved[1044];
} StorePage;
typedef struct { uint32_t magic,size,crc; StorePage page; } Sector;
typedef struct { uint32_t crc; Label name; uint8_t linked; } Entry;
typedef struct { uint32_t generation,crc; } PageIndex;
_Static_assert(sizeof(SequenceImage)==188 && sizeof(SoundImage)==284,"F12 wire records");
_Static_assert(sizeof(Sector)==4096 && sizeof(StorePage)==SECTOR_MAX,"F12 sector");
_Static_assert(NSLOT==8 && SLOT_SECT==4 && SLOTS_AT==0x97000u &&
    SLOTS_AT+GROUPS*2*sizeof(Sector)==0xB7000u,"FM-1 slot window");
static Entry users[SOUNDS],songs[SONGS];
static PageIndex pages_index[GROUPS];
static unsigned protected_slots;
static int uniform(const void *src,unsigned n,uint8_t byte){
    const uint8_t *p=src;
    while(n--)if(*p++!=byte)return 0;
    return 1;
}
static int sequence_valid(const SequenceImage *s){
    const PitchLane *p=&s->pitch;
    if(!valid_song(&s->song) || s->tempo<40 || s->tempo>240 ||
       s->reserved[0] || s->reserved[1] || !valid_lane(p))return 0;
    return 1;
}
static int image_valid(const SoundImage *s){
    FxPatch f=s->fx;
    return valid_patch(&s->patch) && valid_tone(s->tone) &&
        f.program>=FX_DIST && f.program<=FX_PITCH && f.on<=1 && f.x<=127 && f.y<=63 &&
        !s->reserved[0] && !s->reserved[1] && s->linked<=1 &&
        (s->linked?sequence_valid(&s->sequence):uniform(&s->sequence,sizeof s->sequence,0));
}
static int sector_valid(const Sector *s,unsigned i){
    const StorePage *p=&s->page;
    if(s->magic!=PAGE_MAGIC || s->size!=sizeof *p || p->version!=5 ||
       p->group!=i/2 || p->side!=i%2 || !p->generation ||
       (p->generation&1u)==p->side || bank_crc_n(p,sizeof *p)!=s->crc ||
       !uniform(p->reserved,sizeof p->reserved,0))return 0;
    for(unsigned j=0;j<8;j++)
        if(!uniform(p->sounds+j,sizeof(SoundImage),0) && !image_valid(p->sounds+j))return 0;
    for(unsigned j=0;j<4;j++)
        if(!uniform(p->songs+j,sizeof(SequenceImage),0) && !sequence_valid(p->songs+j))return 0;
    return 1;
}
#ifdef DINGHY_HOST
// Same erase / payload / commit order as area_save. All faults are RAM only.
static uint8_t test_store[32][4096];
static unsigned test_initialized,test_failure,test_writes;
#endif
static int store_read(unsigned sector,unsigned offset,void *dst,unsigned n){
    if(sector>=32 || offset>=4096 || n>4096-offset)return 0;
#ifdef DINGHY_HOST
    if(!test_initialized){memset(test_store,255,sizeof test_store);test_initialized=1;}
    memcpy(dst,test_store[sector]+offset,n);
#else
    if(!flash_ok)return 0;
    // The board driver masks interrupts per transfer. Bound the transfer
    // size and yield between chunks, also for the one-record MIDI path.
    uint8_t *out=dst;
    while(n){
        unsigned k=n>32?32:n;
        if(st_read(SLOTS_AT+4096u*sector+offset,out,k))return 0;
        offset+=k;out+=k;n-=k;
        yield_wet();
    }
#endif
    return 1;
}
static int store_commit(unsigned i,const Sector *s){
    if(i>=32 || !sector_valid(s,i) || !save_idle())return 0;
#ifdef DINGHY_HOST
    ++test_writes;
    uint8_t *raw=test_store[i];
    memset(raw,255,4096);
    if(test_failure==1)return 0;
    memcpy(raw+12,&s->page,test_failure==2?1611:sizeof s->page);
    if(test_failure==2)return 0;
    memcpy(raw,s,test_failure==3?6:12);
    if(test_failure==4)raw[41]^=1;
    return test_failure!=3;
#else
    return !area_save(SLOTS_AT+4096u*i,1,PAGE_MAGIC,&s->page,sizeof s->page);
#endif
}
static void index_sector(const Sector *s){
    const StorePage *p=&s->page;
    unsigned g=p->group;
    pages_index[g]=(PageIndex){p->generation,s->crc};
    for(unsigned j=0;j<8;j++){
        const SoundImage *x=p->sounds+j;
        unsigned n=g*8+j;
        users[n]=(Entry){bank_crc_n(x,sizeof *x),x->patch.name,x->linked};
        if(n<16 && !users[n].name.text[0])users[n].name=bank.patch[n].name;
    }
    for(unsigned j=0;j<4;j++){
        const SequenceImage *x=p->songs+j;
        unsigned n=g*4+j;
        songs[n]=(Entry){bank_crc_n(x,sizeof *x),x->song.name,0};
        if(n<8 && !songs[n].name.text[0])songs[n].name=bank.song[n].name;
    }
}
// Do not extend the main loop's permanent frame by a sector, or put
// erase/readback buffers on the ordinary SEL/Program Change path.
static __attribute__((noinline)) void scan_pages(void){
    Sector s;
    protected_slots=0;
    memset(pages_index,0,sizeof pages_index);
    memset(users,0,sizeof users);memset(songs,0,sizeof songs);
    for(unsigned j=0;j<16;j++)users[j].name=bank.patch[j].name;
    for(unsigned j=0;j<8;j++)songs[j].name=bank.song[j].name;
    for(unsigned i=0;i<32;i++){
#ifndef DINGHY_HOST
        fm1_wdt_feed();
#endif
        if(!store_read(i,0,&s,sizeof s))protected_slots|=1u<<(i/4);
        else if(!uniform(&s,sizeof s,255)){
            if(!sector_valid(&s,i))protected_slots|=1u<<(i/4);
            else if(s.page.generation>pages_index[i/2].generation)index_sector(&s);
        }
    }
}
static int read_entry(unsigned kind,unsigned index,void *out){
    if(kind>1 || index>=(kind?SONGS:SOUNDS))return 0;
    const Entry *entry=kind?songs+index:users+index;
    if(!entry->name.text[0])return 0;
    unsigned g=kind?index/4:index/8;
    unsigned gen=pages_index[g].generation;
    unsigned len=kind?sizeof(SequenceImage):sizeof(SoundImage);
    unsigned offset=kind?__builtin_offsetof(Sector,page.songs):__builtin_offsetof(Sector,page.sounds);
    if(gen){
        unsigned sector=g*2+((gen-1)&1);
        if(!store_read(sector,offset+len*(index%(kind?4:8)),out,len) ||
           bank_crc_n(out,len)!=entry->crc)return 0;
        if(!uniform(out,len,0))return kind?sequence_valid(out):image_valid(out);
    }
    // A blank F12 record inherits its F05-F10 value, if one exists.
    if(kind && index<8){
        SequenceImage *x=out;
        *x=(SequenceImage){bank.pitch[index],bank.song[index],cfg.tempo,{0}};
        return sequence_valid(x);
    }
    if(!kind && index<16){
        SoundImage *x=out;
        *x=(SoundImage){.tone=bank.tone[index],.fx=bank.fx[index],.patch=bank.patch[index]};
        return image_valid(x);
    }
    return 0;
}
static SequenceImage freeze_sequence(Label name){
    return (SequenceImage){lane_state(),{name,pattern},cfg.tempo,{0}};
}
static __attribute__((noinline)) unsigned save_entry(unsigned type,unsigned n,Label name,int link){
    if(!save_idle())return 2;
    if(type>1 || n>=(type?SONGS:SOUNDS) || !valid_label(name))return 4;
    unsigned group=type?n/4:n/8,slot_number=group/2;
    PageIndex old=pages_index[group];
    if(old.generation==~0u || (protected_slots&(1u<<slot_number)))return 3;
    unsigned dst=group*2+(old.generation&1);
    Sector fresh,check;
    memset(&fresh,0,sizeof fresh);
    // Re-admit the entire existing 16 KiB platform slot, including unused
    // tails. Never erase an unrecognized sector or silently adopt torn data.
    for(unsigned i=4*slot_number;i<4*slot_number+4;i++){
#ifndef DINGHY_HOST
        fm1_wdt_feed();
#endif
        if(!store_read(i,0,&check,sizeof check))return 3;
        int blank=uniform(&check,sizeof check,255);
        if(!blank && !sector_valid(&check,i))return 3;
        if(i/2!=group)continue;
        if(i==dst){
            if(!blank && check.page.generation>=old.generation)return 3;
        }else if(old.generation){
            if(blank || check.page.generation!=old.generation || check.crc!=old.crc)return 3;
            fresh=check;
        }else if(!blank)return 3;
    }
    StorePage *p=&fresh.page;
    p->version=5;p->group=group;p->side=dst%2;p->generation=old.generation+1;
    if(type)p->songs[n%4]=freeze_sequence(name);
    else{
        SoundImage *x=p->sounds+n%8;
        memset(x,0,sizeof *x);
        capture(&x->patch,&mono.patch,&pair,&filter_patch,name);
        x->tone=pair.motion.tone;x->fx=pair.motion.fx;
        if(link){x->linked=1;x->sequence=freeze_sequence(song_name);}
    }
    fresh.magic=PAGE_MAGIC;fresh.size=sizeof *p;fresh.crc=bank_crc_n(p,sizeof *p);
    if(!save_idle())return 2;
    if(!store_commit(dst,&fresh) || !store_read(dst,0,&check,sizeof check) ||
       !sector_valid(&check,dst) || !same_bytes(&fresh,&check,sizeof check))return 4;
    index_sector(&check);
    if(type){song_name=name;pattern_dirty=0;}
    else{patch_name=name;sound_dirty=0;loaded_program=0;}
    return 1;
}
