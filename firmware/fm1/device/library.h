/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * Explicit byte fields only. Never persist voices, MIDI, derived rates,
 * safety switches, edit cursors or transport ownership. */
#pragma once
#include "records.h"
#ifdef SWARA_F06
#ifdef SWARA_F12_BANK
#include "f12_bank.h"
_Static_assert(FACTORY_COUNT==56,"F12 compact factory bank");
#else
#include "factory_bank.h"
#endif
#ifdef SWARA_F07
#ifdef SWARA_F08
enum { BANK_SCHEMA=4, OLD_LENGTH=2056 };
#else
enum { BANK_SCHEMA=3, OLD_LENGTH=2056 };
#endif
#else
enum { BANK_SCHEMA=2, OLD_LENGTH=2056 };
#endif
static uint8_t loaded_program;
static int valid_tone(Tone t){
    return t.fine>=-256 && t.fine<=256 && t.track>=-50 && t.track<=50 && !t.reserved;
}
#else
enum { BANK_SCHEMA=1 };
#endif
typedef struct { Label name; Pattern data; } Song;
typedef struct {
    uint32_t magic,schema,generation;
    Sound patch[16];
    Song song[8];
#ifdef SWARA_F06
    Tone tone[16];
#endif
#ifdef SWARA_F07
    PitchLane pitch[8];
#endif
#ifdef SWARA_F08
    FxPatch fx[16];
#endif
    uint32_t checksum;
} Library;
_Static_assert(sizeof(Sound)==85 && sizeof(Song)==85 && sizeof(Library)==(BANK_SCHEMA==4?2984:BANK_SCHEMA==3?2920:BANK_SCHEMA==2?2120:2056),"sound library record layout");
_Static_assert(sizeof(Library)<=SECTOR_MAX && BLOBS_AT==0xF4000u,"FM-1 sound library");
static const char alphabet[]=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
static Label patch_name={"INIT"},song_name={"INIT"};
static Library bank,next_bank;
static unsigned active_copy;
static int same_bytes(const void *a,const void *b,unsigned n){
    const uint8_t *x=a,*y=b;
    while(n--)if(*x++!=*y++)return 0;
    return 1;
}
static void capture(Sound *s,const SwControls *c,const DualPatch *d,const FilterPatch *f,Label name){
    const ModPatch *m=&d->motion;
    s->name=name;
    s->shape[0]=d->shape[0];s->shape[1]=d->shape[1];
    s->tmb[0]=c->timbre;s->tmb[1]=d->second;
    s->range[0]=c->range;s->range[1]=d->range2;
    s->detune=d->detune;s->op=d->op;s->balance=d->balance;
    s->sub=d->sub;s->noise=d->noise;s->subshape=d->subshape;
    s->mask=d->mask;s->trim=d->trim;s->cut=f->cut;s->res=f->res;
    s->amp[0]=c->attack;s->amp[1]=c->decay;s->amp[2]=c->sustain;s->amp[3]=c->release;
    memcpy(s->env,m->env1,sizeof s->env);
    memcpy(s->lfo,m->lfo,sizeof s->lfo);
    memcpy(s->route,m->mod,sizeof s->route);
    s->depth_env=m->depth_env;s->depth_lfo=m->depth_lfo;
}
static void recall(const Sound *s){
    SwControls *c=&mono.patch;
    ModPatch *m=&pair.motion;
#ifdef SWARA_F06
    m->tone=(Tone){0};
    loaded_program=0;
#endif
#ifdef SWARA_F08
#ifdef SWARA_F12
    if(!fx_lock){
#endif
    m->fx=(FxPatch)FX_INIT;
    ++m->recall;
#ifdef SWARA_F09
#ifndef SWARA_F12_LIVE
    fine_select=0;
#endif
    space.on=0; // Factory and older records. A stored Clouds mix overrides this.
#endif
#ifdef SWARA_F12
    }
#endif
#endif
    patch_name=s->name;
    pair.shape[0]=s->shape[0];pair.shape[1]=s->shape[1];
    c->timbre=s->tmb[0];pair.second=s->tmb[1];c->range=s->range[0];pair.range2=s->range[1];
    pair.detune=s->detune;pair.op=s->op;pair.balance=s->balance;
    pair.sub=s->sub;pair.noise=s->noise;pair.subshape=s->subshape;
    pair.mask=s->mask;pair.trim=s->trim;filter_patch.cut=s->cut;filter_patch.res=s->res;
    c->attack=s->amp[0];c->decay=s->amp[1];c->sustain=s->amp[2];c->release=s->amp[3];
    memcpy(m->env1,s->env,sizeof s->env);
    memcpy(m->lfo,s->lfo,sizeof s->lfo);
    memcpy(m->mod,s->route,sizeof s->route);
    m->depth_env=s->depth_env;m->depth_lfo=s->depth_lfo;
    sound_dirty=0;++motion_edit;
}
static const Label builtins[]={{"INIT"},{"AMBER BASS"},{"GLASS FM"}};
static void factory_sound(unsigned i){
    static const SwControls c=SW_DEFAULTS;
    static const DualPatch d=DUAL_INIT;
    static const FilterPatch f={0,222,9};
    Sound s;
    capture(&s,&c,&d,&f,builtins[i]);
    if(i==1){s.sub=64;s.tmb[0]=45;s.amp[2]=48;s.depth_env=45;}
    if(i==2){s.shape[0]=10;s.tmb[0]=66;s.amp[1]=76;s.amp[2]=0;s.amp[3]=65;}
    recall(&s);
}
static unsigned name_glyph(char c){
    for(unsigned i=0;i<sizeof alphabet-1;i++)if(c==alphabet[i])return i;
    return sizeof alphabet-1;
}
static int valid_label(Label n){
    int seen=0,end=0;
    for(int i=0;i<11;i++){
        if(!n.text[i]){end=1;continue;}
        if(end || name_glyph(n.text[i])>=sizeof alphabet-1)return 0;
        if(n.text[i]!=' ')seen=1;
    }
    return seen && end;
}
static int valid_patch(const Sound *s){
    if(!valid_label(s->name) || s->op>13 || s->subshape>10 || s->mask>15 || s->trim>180 ||
       s->cut>254 || s->res>63 || s->depth_env>63 || s->depth_lfo>63 ||
       s->detune>127 || s->balance>127 || s->sub>127 || s->noise>127)return 0;
    for(int i=0;i<2;i++){
        const ModLfo *l=&s->lfo[i];
        if(s->shape[i]>34 || s->tmb[i]>127 || s->range[i]<-48 || s->range[i]>48 ||
           l->wave>20 || l->rate>127 || l->attack>127 || l->mode>3 || l->sync>1 || l->division>7)return 0;
    }
    for(int i=0;i<4;i++)if(s->amp[i]>127 || s->env[i]>127)return 0;
    for(int i=0;i<12;i++){
        const Route *r=&s->route[i];
        int unused_cv=0;
#ifdef SWARA_F06
        unused_cv=(r->source==10 || r->source==11) && !r->amount;
#endif
        if(r->source>=32 || (!source_text[r->source] && !unused_cv) || r->destination>=27 || !dest_text[r->destination] ||
           r->amount<-63 || r->amount>63)return 0;
    }
    return 1;
}
static int valid_song(const Song *s){
    const Pattern *p=&s->data;
    if(!valid_label(s->name) || !p->length || p->length>16 || p->rotation>15 || p->division>11 ||
       p->gate<5 || p->gate>100 || p->swing>127 || p->groove>5 || p->direction>4 ||
       !p->octaves || p->octaves>4 || p->rhythm>15 || p->mode>2)return 0;
    for(int i=0;i<16;i++){
        const Cell *a=&p->cell[i];
        if(a->note>127 || a->event>SEQ_TIE || (a->velocity&143) || a->cc>15)return 0;
    }
    return 1;
}
static uint32_t bank_crc_n(const void *b,unsigned n){
    const uint8_t *p=(const uint8_t *)b;
#ifdef DINGHY_HOST
    uint32_t v=~0u;
    while(n--){
        v^=*p++;
        for(int i=0;i<8;i++)v=(v>>1)^((v&1)?0xedb88320u:0);
    }
    return ~v;
#else
    return crc32(p,n);
#endif
}
static uint32_t bank_crc(const Library *b){return bank_crc_n(b,sizeof(*b)-4);}
#ifdef SWARA_F07
static int valid_lane(const PitchLane *lane){
    if(lane->type>3 || lane->play>2 || lane->tuning>=SCALE_COUNT || lane->ready>3 ||
           ((lane->type&1) && !(lane->ready&1)) || (lane->type==2 && !(lane->ready&2)))return 0;
    for(int j=0;j<16;j++)
        if(lane->cv[j]<0 || lane->cv[j]>127*1024 || lane->degree[j]<-512 || lane->degree[j]>512)return 0;
    return 1;
}
#endif
static int bank_valid(const Library *b){
    static const Sound zero;
    if(b->magic!=0x35464d53u || b->schema!=BANK_SCHEMA || !b->generation || bank_crc(b)!=b->checksum)return 0;
#ifdef SWARA_F06
#ifdef SWARA_F08
    for(unsigned i=0;i<16;i++){
        FxPatch f=b->fx[i];
        if(f.program>FX_PITCH || f.on>1 || f.x>127 || f.y>63 ||
           (!f.program && (b->patch[i].name.text[0] || f.on || f.x || f.y)))return 0;
    }
#endif
    for(unsigned i=0;i<16;i++)if(!valid_tone(b->tone[i]))return 0;
#endif
    for(unsigned i=0;i<16;i++)
        if(!same_bytes(&b->patch[i],&zero,sizeof zero) && !valid_patch(&b->patch[i]))return 0;
#ifdef SWARA_F07
    for(unsigned i=0;i<8;i++){
        const PitchLane *lane=&b->pitch[i];
        if(!valid_lane(lane))return 0;
    }
#endif
    for(unsigned i=0;i<8;i++)
        if(!same_bytes(&b->song[i],&zero,sizeof zero) && !valid_song(&b->song[i]))return 0;
    return 1;
}
static int blank_bytes(unsigned i,unsigned length){
#ifdef DINGHY_HOST
    for(unsigned j=length?length+4:0;j<sizeof host_blob[i];j++)if(host_blob[i][j])return 0;
#else
    if(!flash_ok)return 0;
    uint8_t bytes[64];
    for(unsigned j=length?length+12:0;j<4096;){
        unsigned n=4096-j<sizeof bytes?4096-j:sizeof bytes;
        if(st_read(BLOBS_AT+i*4096u+j,bytes,n))return 0;
        for(unsigned k=0;k<n;k++)if(bytes[k]!=255)return 0;
        j+=n;
    }
#endif
    return 1;
}
static int read_copy(unsigned i,Library *b){
    if(!blob_load(i,b,sizeof *b))return bank_valid(b);
#ifdef SWARA_F06
    // Upgrade only in RAM. Check the original CRC and sector boundary
    // before consuming any bytes past the legacy payload.
    for(unsigned schema=1;schema<BANK_SCHEMA;schema++){
        unsigned length=schema==1?OLD_LENGTH:schema==2?2120:2920;
        if(blob_load(i,b,length) || b->schema!=schema || !blank_bytes(i,length))continue;
        uint32_t stored;
        memcpy(&stored,(const uint8_t *)b+length-4,4);
        if(stored!=bank_crc_n(b,length-4))return 0;
        memset((uint8_t*)b+length-4,0,sizeof(*b)-length+4);
#ifdef SWARA_F07
        if(schema<3)for(int j=0;j<8;j++)b->pitch[j].play=2;
#ifdef SWARA_F08
        for(int j=0;j<16;j++)b->fx[j]=(FxPatch)FX_INIT;
#endif
#endif
        b->schema=BANK_SCHEMA;b->checksum=bank_crc(b);
        return bank_valid(b);
    }
#endif
    return 0;
}
#ifdef SWARA_F12
#include "user_store.h"
#endif
static void scan_library(void){
    static const Library empty={0};
    bank=empty;active_copy=1;
    for(unsigned i=0;i<2;++i){
        if(read_copy(i,&next_bank) && next_bank.generation>bank.generation){
            bank=next_bank;active_copy=i;
        }
    }
#ifdef SWARA_F12
    scan_pages();
#endif
}
#ifdef SWARA_F09
#ifdef SWARA_F12_RC
// Shared by the panel, initialization, both journals and the final check
// with IRQs masked. No UI, SPI or interrupt-changing calls in this predicate.
static int tail_settled(void){
    // Retain more than two full maximum delay intervals on wet patches.
    return silent_blocks>=((space.on || pair.motion.fx.on || cloud_busy || fx_busy)?440u:86u);
}
static unsigned storage_reason(void){
    unsigned reason=storage_device();
    if(reason)return reason;
    if((reason=save_inputs()))return reason;
    if(record_mode || seq_owned || seq_request || was_playing)return SAVE_STOP;
    if(mk_back[3] || trs_lost || fm1_ms-midi_activity<500u)return SAVE_MIDI;
    if(fm1_in.buttons || fm1_ms-last_change<500u || fm1_ms-last_entry<500u)return SAVE_SETTLE;
    if(!quiet() || click_left || cloud_done!=cloud_posted)return SAVE_TAIL;
    if(save_pause && (panic_seen!=mono.panic || fx_busy || cloud_busy))return SAVE_PAUSING;
    return SAVE_READY;
}
#ifndef DINGHY_HOST
static int swara_flash_permit(uint32_t off){
    if(storage_device())return 0;
    if(FL_IN(off,1,FL_OTA_LO,FL_OTA_HI))return 1; // dedicated maintenance session
    if(!flash_irqs_live)return off==SETTINGS_AT || off==BLOBS_AT+8192u;
    if(!FL_IN(off,1,SLOTS_AT,SLOTS_AT+32*4096u) &&
       !FL_IN(off,1,SETTINGS_AT,SETTINGS_AT+4096u) &&
       !FL_IN(off,1,BLOBS_AT+8192u,BLOBS_AT+12288u))return 0;
    return storage_reason()==SAVE_READY && (save_pause || tail_settled());
}
#endif
#endif
static unsigned save_reason(void){
#ifdef SWARA_F12_RC
    unsigned gate=storage_reason();
    if(gate)return gate;
#endif
    unsigned reason=save_inputs();
    if(reason)return reason;
    if(save_pause){
        // Single core. Only the ISR acknowledges a new panic generation.
        // Also let the foreground finish any already posted wet block.
        if(panic_seen!=mono.panic || !quiet() || fx_busy || cloud_busy ||
           cloud_posted!=cloud_done || click_left)return SAVE_PAUSING;
    }else{
        if(!quiet() || click_left || fx_busy || cloud_busy || space.on)return SAVE_TAIL;
        if(filter_patch.on)return SAVE_PREPARE;
    }
    if(fm1_ms-last_change<500u || fm1_ms-last_entry<500u)return SAVE_SETTLE;
    return SAVE_READY;
}
static void pause_for_save(void){
    save_pause=1;
    ++mono.panic;
}
static int save_idle(void){return save_reason()==SAVE_READY;}
#else
static int save_idle(void){
#ifdef SWARA_F08
    if(fx_busy || filter_trip)return 0;
#endif
    return quiet() && !any_midi() && !clk_run && !clk_req && !clk_ext() && !clk_ext_lock &&
        !filter_patch.on && !midi_sustain && !click_left && !fm1_in.notes && fm1_ms-last_change>=500u && fm1_ms-last_entry>=500u;
}
#endif
#ifndef SWARA_F12
static unsigned write_record(unsigned kind,unsigned index,Label name){
    unsigned dst=1-active_copy;
    if(!save_idle())return 2;
    if(kind>1 || index>=(kind?8u:16u) || !valid_label(name) || bank.generation==~0u)return 4;
    // Refuse to erase anything except an erased sector or the older valid
    // F05 copy. Recheck both before erasing. A damaged copy is read-only.
    if(bank.generation){
        if(!read_copy(active_copy,&next_bank) || !same_bytes(&next_bank,&bank,sizeof bank))return 3;
    }else if(!blank_bytes(active_copy,0))return 3;
    if(read_copy(dst,&next_bank)){
        if(next_bank.generation>=bank.generation || !blank_bytes(dst,sizeof(Library)))return 3;
    }else if(!blank_bytes(dst,0))return 3;
    next_bank=bank;
    next_bank.magic=0x35464d53u;next_bank.schema=BANK_SCHEMA;next_bank.generation++;
    if(kind)next_bank.song[index]=(Song){name,pattern};
    else capture(&next_bank.patch[index],&mono.patch,&pair,&filter_patch,name);
#ifdef SWARA_F06
#ifdef SWARA_F08
    if(!kind)next_bank.fx[index]=pair.motion.fx;
#endif
    if(!kind)next_bank.tone[index]=pair.motion.tone;
#endif
#ifdef SWARA_F07
    if(kind)next_bank.pitch[index]=lane_state();
#endif
    next_bank.checksum=bank_crc(&next_bank);
    if(!bank_valid(&next_bank))return 4;
    if(!save_idle())return 2;
    static Library verify;
    if(blob_save(dst,&next_bank,sizeof next_bank) || !read_copy(dst,&verify) ||
       !same_bytes(&verify,&next_bank,sizeof verify))return 4;
    bank=verify;active_copy=dst;
    if(kind){song_name=name;pattern_dirty=0;}
    else {
        patch_name=name;sound_dirty=0;
#ifdef SWARA_F06
        loaded_program=0;
#endif
    }
    return 1;
}
#endif
