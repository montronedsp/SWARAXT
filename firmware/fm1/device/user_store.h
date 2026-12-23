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
#ifdef SWARA_F12_RC
// A zero extension denotes a record saved before v7. Keep original record
// offsets so the indexed single-sound read and its CRC stay compatible.
typedef struct { CloudPatch clouds; uint8_t mode; } SoundEffects;
enum { MODE_UNSAVED, MODE_HD, MODE_LEGACY };
static SoundEffects user_effects[SOUNDS];
_Static_assert(sizeof(SoundEffects)==5,"effect extension wire size");
#endif
typedef struct {
    uint32_t version,group,side,generation;
    SoundImage sounds[8];
    SequenceImage songs[4];
#ifdef SWARA_F12_RC
    SoundEffects effects[8];
    uint8_t reserved[1044-8*sizeof(SoundEffects)];
#else
    uint8_t reserved[1044];
#endif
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
#ifdef SWARA_F12_RC
// Both RC1 and RC2 pages establish ownership. Older pages are upgraded
// only by an ordinary replacement commit or confirmed initialization.
enum { FIRST_OWNED_VERSION=6, OWNED_PAGE_VERSION=7 };
static int effects_valid(const SoundEffects *e){
    return e->mode>=MODE_HD && e->mode<=MODE_LEGACY && e->clouds.mix<=127 &&
        e->clouds.decay<=127 && e->clouds.damp<=127 && e->clouds.on<=1;
}
static unsigned protected_groups,owned_groups,unreadable_groups;
#else
static unsigned protected_slots;
#endif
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
    if(s->magic!=PAGE_MAGIC || s->size!=sizeof *p || (
#ifdef SWARA_F12_RC
       p->version!=OWNED_PAGE_VERSION && p->version!=FIRST_OWNED_VERSION &&
#endif
       p->version!=5) ||
       p->group!=i/2 || p->side!=i%2 || !p->generation ||
       (p->generation&1u)==p->side || bank_crc_n(p,sizeof *p)!=s->crc ||
       !uniform(p->reserved,sizeof p->reserved,0))return 0;
    for(unsigned j=0;j<8;j++){
        int empty=uniform(p->sounds+j,sizeof(SoundImage),0);
        if(!empty && !image_valid(p->sounds+j))return 0;
#ifdef SWARA_F12_RC
        const SoundEffects *e=p->effects+j;
        if(!uniform(e,sizeof *e,0) &&
           (p->version!=OWNED_PAGE_VERSION || empty || !effects_valid(e)))return 0;
#endif
    }
    for(unsigned j=0;j<4;j++)
        if(!uniform(p->songs+j,sizeof(SequenceImage),0) && !sequence_valid(p->songs+j))return 0;
    return 1;
}
#ifdef DINGHY_HOST
// Same erase / payload / commit order as area_save. All faults are RAM only.
static uint8_t test_store[32][4096];
static unsigned test_initialized,test_failure,test_writes;
#ifdef SWARA_F12_RC
static unsigned test_read_once;
static int nor_program(uint8_t *sector,unsigned offset,const void *src,unsigned n){
    const uint8_t *in=src;
    if(!n || offset>=4096 || n>256-(offset&255u))return 0;
    for(unsigned j=0;j<n;j++)if((sector[offset+j]&in[j])!=in[j])return 0;
    for(unsigned j=0;j<n;j++)sector[offset+j]&=in[j];
    return 1;
}
static unsigned test_read_failure; // One-based sector number; zero = none.
#endif
#endif
static int store_read(unsigned sector,unsigned offset,void *dst,unsigned n){
    if(sector>=32 || offset>=4096 || n>4096-offset)return 0;
#ifdef DINGHY_HOST
#ifdef SWARA_F12_RC
    if(test_read_once==sector+1){test_read_once=0;return 0;}
    if(test_read_failure==sector+1)return 0;
#endif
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
#ifdef SWARA_F12_RC
    // Same v7 bytes, but size, CRC and identity now precede the rest of the
    // payload. Commit only the magic last. Never issue a cross-page program.
    const uint8_t *bytes=(const uint8_t*)s;
#ifdef DINGHY_HOST
    ++test_writes;
    uint8_t *raw=test_store[i];
    memset(raw,255,test_failure==6?128:4096);
    if(test_failure==1 || test_failure==6)return 0;
    unsigned limit=test_failure==2?1623:4096;
    for(unsigned pos=4;pos<limit;){
        unsigned n=256-(pos&255);
        if(n>limit-pos)n=limit-pos;
        if(!nor_program(raw,pos,bytes+pos,n))return 0;
        pos+=n;
    }
    if(test_failure==2)return 0;
    if(!nor_program(raw,0,bytes,test_failure==3?2:4))return 0;
    if(test_failure==4)raw[41]^=1;
    return test_failure!=3 && test_failure!=5;
#else
    uint32_t off=SLOTS_AT+4096u*i,took;
    fm1_wdt_feed();
    return flash_ok && !fl_erase4k(off,&took) &&
        !fl_write(off+4,bytes+4,4092) && !fl_write(off,bytes,4);
#endif
#else
#ifdef DINGHY_HOST
    ++test_writes;
    uint8_t *raw=test_store[i];
    memset(raw,255,4096);
    if(test_failure==1)return 0;
    memcpy(raw+12,&s->page,test_failure==2?1611:sizeof s->page);
    if(test_failure==2)return 0;
    memcpy(raw,s,test_failure==3?6:12);
    if(test_failure==4)raw[41]^=1;
#ifdef SWARA_F12_RC
    if(test_failure==5)return 0; // A complete commit whose acknowledgement was lost.
#endif
    return test_failure!=3;
#else
    return !area_save(SLOTS_AT+4096u*i,1,PAGE_MAGIC,&s->page,sizeof s->page);
#endif
#endif
}
static void index_sector(const Sector *s){
    const StorePage *p=&s->page;
    unsigned g=p->group;
    pages_index[g]=(PageIndex){p->generation,s->crc};
    for(unsigned j=0;j<8;j++){
        const SoundImage *x=p->sounds+j;
        unsigned n=g*8+j;
#ifdef SWARA_F12_RC
        user_effects[n]=p->effects[j];
#endif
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
#ifdef SWARA_F12_RC
static int generation_newer(uint32_t a,uint32_t b){
    return a && (!b || (a!=b && (uint32_t)(a-b)<0x80000000u));
}
static uint32_t next_generation(uint32_t old){
    // Generation zero is reserved. The next valid number after odd UINT32_MAX
    // must be even so the commit targets the other sector.
    return old==UINT32_MAX?2u:old+1u;
}
static int swara_torn(const Sector *s,unsigned sector){
    const StorePage *p=&s->page;
    if((p->version!=5 && p->version!=FIRST_OWNED_VERSION && p->version!=OWNED_PAGE_VERSION) ||
       p->group!=sector/2 || p->side!=sector%2 || !p->generation ||
       (p->generation&1u)==p->side)return 0;
    // Require independent header evidence, not magic or a payload prefix
    // alone. A partial commit can leave some magic bits erased.
    if(s->size==sizeof *p && (s->magic&PAGE_MAGIC)==PAGE_MAGIC &&
       s->crc!=UINT32_MAX)return 1;
    // Old header-last writes may have no header at all. Require at least
    // one complete nonempty record and a plausible unused tail. Ambiguous
    // early interruptions need owner-confirmed reclamation.
    if(!uniform(s,12,255) || (!uniform(p->reserved,sizeof p->reserved,255) &&
                              !uniform(p->reserved,sizeof p->reserved,0)))return 0;
    for(unsigned j=0;j<8;j++)if(image_valid(p->sounds+j))return 1;
    for(unsigned j=0;j<4;j++)if(sequence_valid(p->songs+j))return 1;
    return 0;
}
static void index_group(unsigned g,const Sector *latest,unsigned foreign,int readable){
    unsigned bit=1u<<g;
    if(latest->page.generation)index_sector(latest);
    else{
        pages_index[g]=(PageIndex){0,0};
        memset(users+8*g,0,8*sizeof *users);
        memset(user_effects+8*g,0,8*sizeof *user_effects);
        memset(songs+4*g,0,4*sizeof *songs);
        if(g<2){
            for(unsigned j=0;j<8;j++)users[8*g+j].name=bank.patch[8*g+j].name;
            for(unsigned j=0;j<4;j++)songs[4*g+j].name=bank.song[4*g+j].name;
        }
    }
    if(latest->page.generation && latest->page.version>=FIRST_OWNED_VERSION)owned_groups|=bit;
    else owned_groups&=~bit;
    if(!readable || foreign)protected_groups|=bit;
    else protected_groups&=~bit;
}
static int read_group(unsigned g,Sector *latest,Sector *scratch){
    unsigned foreign=0;
    int readable=1;
    memset(latest,0,sizeof *latest);
    for(unsigned i=2*g;i<2*g+2;i++){
#ifndef DINGHY_HOST
        fm1_wdt_feed();
#endif
        if(!store_read(i,0,scratch,sizeof *scratch)){readable=0;continue;}
        if(sector_valid(scratch,i)){
            if(generation_newer(scratch->page.generation,latest->page.generation))
                *latest=*scratch;
        }else if(!uniform(scratch,sizeof *scratch,255) && !swara_torn(scratch,i))
            foreign=1;
    }
    // A read failure cannot authorize an erase or hide a previously indexed
    // sound during an ordinary save. A subsequent complete read re-admits it.
    if(readable){
        unreadable_groups&=~(1u<<g);
        index_group(g,latest,foreign,1);
    }else{
        unreadable_groups|=1u<<g;
        protected_groups|=1u<<g;
    }
    return readable;
}
// Only foreground entry points can acquire this pair. Wet service may run
// between reads but neither the worker nor either ISR calls the store.
static Sector store_workspace[2]
#ifndef DINGHY_HOST
    __attribute__((section(".pool.storage"),aligned(4)))
#endif
    ;
static unsigned store_owned;
static int rescan_group(unsigned g){
    if(store_owned || g>=GROUPS)return 0;
    store_owned=1;
    int ok=read_group(g,store_workspace,store_workspace+1);
    store_owned=0;
    return ok;
}
static __attribute__((noinline)) void scan_pages(void){
    if(store_owned)return;
    protected_groups=owned_groups=0;
    memset(user_effects,0,sizeof user_effects);
    memset(pages_index,0,sizeof pages_index);
    memset(users,0,sizeof users);memset(songs,0,sizeof songs);
    for(unsigned j=0;j<16;j++)users[j].name=bank.patch[j].name;
    for(unsigned j=0;j<8;j++)songs[j].name=bank.song[j].name;
    for(unsigned g=0;g<GROUPS;g++)
        if(!rescan_group(g))rescan_group(g);
}
static int group_needs_init(unsigned type,unsigned n){
    return !!(protected_groups&(1u<<(type?n/4:n/8)));
}
static unsigned library_pending(void){
    unsigned n=0;
    for(unsigned g=0;g<GROUPS;g++)if(!(owned_groups&(1u<<g)) || (protected_groups&(1u<<g)))++n;
    return n;
}
#else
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
#endif
static int read_entry(unsigned kind,unsigned index,void *out){
    if(kind>1 || index>=(kind?SONGS:SOUNDS))return 0;
    const Entry *entry=kind?songs+index:users+index;
    unsigned g=kind?index/4:index/8;
#ifdef SWARA_F12_RC
    if(unreadable_groups&(1u<<g))return 0;
#endif
    if(!entry->name.text[0])return 0;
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
#ifdef SWARA_F12_RC
static unsigned commit_group(unsigned group,Sector *fresh,Sector *check){
    StorePage *p=&fresh->page;
    p->generation=next_generation(p->generation);
    p->version=OWNED_PAGE_VERSION;
    p->group=group;p->side=(p->generation-1u)&1u;
    unsigned dst=2*group+p->side;
    fresh->magic=PAGE_MAGIC;fresh->size=sizeof *p;
    fresh->crc=bank_crc_n(p,sizeof *p);
    if(!save_idle())return 2;
    const uint32_t generation=p->generation,crc=fresh->crc;
    (void)store_commit(dst,fresh);
    // Keep fresh immutable until the target is reconciled, including when
    // program completion was reported as a failure. Never retry a write.
    if((!store_read(dst,0,check,sizeof *check) && !store_read(dst,0,check,sizeof *check)) ||
       check->page.generation!=generation || check->crc!=crc ||
       !sector_valid(check,dst) || !same_bytes(fresh,check,sizeof *check)){
        read_group(group,fresh,check);
        return 4;
    }
    index_group(group,check,0,1);
    return 1;
}
static unsigned initialize_locked(unsigned group){
    if(group>=GROUPS)return 4;
    if(!save_idle())return 2;
    Sector *fresh=store_workspace,*check=store_workspace+1;
    if(!read_group(group,fresh,check))return 4;
    if((owned_groups&(1u<<group)) && !(protected_groups&(1u<<group)))return 1;
    // Confirmed reclamation writes an identical copy of the active valid
    // records (or an empty anchor). The active sector is never erased.
    unsigned result=commit_group(group,fresh,check);
    if(result!=1)return result;
    // A pair of foreign sectors needs two distinct authorized transactions.
    // Re-read after the anchor so interruption never blesses the other side.
    if(!read_group(group,fresh,check))return 4;
    return (protected_groups&(1u<<group))?commit_group(group,fresh,check):1;
}
typedef struct {
    SoundImage image;
    SoundEffects effects;
} SaveImage;
static SaveImage pending_image;
static void freeze_entry(SaveImage *out,unsigned type,Label name,int link){
    memset(out,0,sizeof *out);
    SoundImage *x=&out->image;
    if(type)x->sequence=freeze_sequence(name);
    else{
        capture(&x->patch,&mono.patch,&pair,&filter_patch,name);
        x->tone=pair.motion.tone;x->fx=pair.motion.fx;
        out->effects=(SoundEffects){space,delay_legacy?MODE_LEGACY:MODE_HD};
        if(link){x->linked=1;x->sequence=freeze_sequence(song_name);}
    }
}
static unsigned save_locked(unsigned type,unsigned n,Label name,int link){
    if(!save_idle())return 2;
    if(type>1 || n>=(type?SONGS:SOUNDS) || !valid_label(name))return 4;
    unsigned group=type?n/4:n/8;
    Sector *fresh=store_workspace,*check=store_workspace+1;
    PageIndex prior=pages_index[group];
    if(!read_group(group,fresh,check))return 4;
    // A changed active copy invalidates the slot name and overwrite consent
    // shown on the panel. Require a new request against the refreshed index.
    if(save_pending && (prior.generation!=pages_index[group].generation ||
                        prior.crc!=pages_index[group].crc))return 4;
    if(group_needs_init(type,n))return 3;
    StorePage *p=&fresh->page;
    SaveImage live;
    freeze_entry(&live,type,name,link);
    const SaveImage *request=save_pending?&pending_image:&live;
    if(type)p->songs[n%4]=request->image.sequence;
    else{
        p->sounds[n%8]=request->image;
        p->effects[n%8]=request->effects;
    }
    unsigned result=commit_group(group,fresh,check);
    if(result==1 && same_bytes(request,&live,sizeof live)){
        if(type){song_name=name;pattern_dirty=0;}
        else{patch_name=name;sound_dirty=0;loaded_program=0;}
    }
    return result;
}
static __attribute__((noinline)) unsigned initialize_group(unsigned group){
    if(store_owned)return 2;
    store_owned=1;
    unsigned result=initialize_locked(group);
    store_owned=0;
    return result;
}
static __attribute__((noinline)) unsigned save_entry(unsigned type,unsigned n,Label name,int link){
    if(store_owned)return 2;
    store_owned=1;
    unsigned result=save_locked(type,n,name,link);
    store_owned=0;
    return result;
}
#else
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
#endif
