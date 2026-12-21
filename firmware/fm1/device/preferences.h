/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * One foreground writer. Append complete, independently checked settings
 * records. Recycle only the inactive log after verifying the other copy. */
#pragma once
typedef struct {
    Setup basic;
    uint8_t pc, factory, fx_lock, seq_lock, classic, speed, output;
} Preferences;
typedef struct {
    uint32_t magic, generation;
    Preferences prefs;
    uint8_t version, reserved[6];
    uint32_t crc;
} PreferenceRecord;
enum { PREF_MAGIC=0x32475053u, PREF_COUNT=128, PREF_SETTLE=2500 };
_Static_assert(sizeof(PreferenceRecord)==32 && sizeof(Preferences)==13,"GLOBAL wire size");
_Static_assert(SETTINGS_AT==0xFC000u && BLOBS_AT==0xF4000u && NBLOB>2,"settings allocation");
// Blob 2 is the first platform application sector after the two legacy banks.
// Never reclaim an unknown blob. Only the dedicated GLOBAL sector can be
// initialized by the owner when it contains an incompatible setup.
static const uint32_t preference_base[2]={SETTINGS_AT,BLOBS_AT+8192u};
typedef struct {
    uint32_t generation;
    unsigned side,slot,next[2],foreign[2],verified[2];
    Preferences saved;
    int readable;
} PreferenceLog;
static PreferenceLog prefs_log;
static uint32_t setup_activity,setup_last_write;
static uint8_t setup_failed,setup_written;
#ifdef DINGHY_HOST
static uint8_t test_prefs[2][4096];
static unsigned prefs_fixture,prefs_fault,prefs_writes,prefs_erases;
#endif

static Preferences preferences(void){
    Preferences p={cfg,pc_enabled,pc_factory,fx_lock,seq_lock,filter_patch.on,
                   envelope_speed,send_sequence};
    // A companion pattern can supply a live tempo. Only a deliberate BPM
    // edit changes the power-on default.
    p.basic.tempo=preferred_tempo;
    return p;
}
static int prefs_valid(const Preferences *p){
    return valid(&p->basic) && p->pc<=1 && p->factory<=1 && p->fx_lock<=1 &&
        p->seq_lock<=1 && p->classic<=1 && p->speed<=3 && p->output<=1;
}
static int prefs_record_valid(const PreferenceRecord *r){
    return r->magic==PREF_MAGIC && r->version==2 && r->generation &&
        r->crc==bank_crc_n(r,sizeof *r-4) && uniform(r->reserved,sizeof r->reserved,0) &&
        prefs_valid(&r->prefs);
}
static int prefs_read(unsigned side,unsigned slot,PreferenceRecord *r){
    if(side>1 || slot>=PREF_COUNT)return 0;
#ifdef DINGHY_HOST
    if(!prefs_fixture){memset(test_prefs,255,sizeof test_prefs);prefs_fixture=1;}
    if(prefs_fault==4)return 0;
    memcpy(r,test_prefs[side]+slot*sizeof *r,sizeof *r);
    return 1;
#else
    return flash_ok && !st_read(preference_base[side]+slot*sizeof *r,r,sizeof *r);
#endif
}
static int prefs_erase(unsigned side){
    if(side>1)return 0;
#ifdef DINGHY_HOST
    ++prefs_erases;
    memset(test_prefs[side],255,4096);
    return prefs_fault!=1;
#else
    uint32_t elapsed;
    fm1_wdt_feed();
    return flash_ok && !fl_erase4k(preference_base[side],&elapsed);
#endif
}
static int prefs_append(unsigned side,unsigned slot,const PreferenceRecord *r){
    if(side>1 || slot>=PREF_COUNT || !prefs_record_valid(r))return 0;
#ifdef DINGHY_HOST
    ++prefs_writes;
    uint8_t *dest=test_prefs[side]+slot*sizeof *r;
    memcpy(dest,r,prefs_fault==2?17:sizeof *r);
    if(prefs_fault==3)dest[11]^=1;
    return prefs_fault!=2 && prefs_fault!=5;
#else
    // Aligned 32-byte record, one NOR page program. CRC comes last.
    return flash_ok && !fl_write(preference_base[side]+slot*sizeof *r,(const uint8_t *)r,sizeof *r);
#endif
}
static int prefs_scan(PreferenceLog *log){
    *log=(PreferenceLog){0};
    for(unsigned side=0;side<2;side++){
        for(unsigned slot=0;slot<PREF_COUNT;slot++){
            PreferenceRecord r;
            if(!prefs_read(side,slot,&r))return 0;
            if(uniform(&r,sizeof r,255))continue;
            log->next[side]=slot+1;
            if(prefs_record_valid(&r)){
                ++log->verified[side];
                if(generation_newer(r.generation,log->generation)){
                    log->saved=r.prefs;
                    log->generation=r.generation;log->side=side;log->slot=slot;
                }
            }else if(!side && !slot && r.magic==STORE_MAGIC){
                Setup legacy;
                memcpy(&legacy,(uint8_t*)&r+12,sizeof legacy);
                uint32_t crc;
                memcpy(&crc,(uint8_t*)&r+8,4);
                if(r.generation==sizeof legacy && valid(&legacy) &&
                   crc==bank_crc_n(&legacy,sizeof legacy)){
                    log->saved.basic=legacy;
                    if(!uniform((uint8_t*)&r+18,14,255))log->foreign[side]=1;
                }else log->foreign[side]=1;
            }else if(r.magic!=PREF_MAGIC || (r.version!=2 && r.version!=255))
                log->foreign[side]=1;
        }
    }
    log->readable=1;
    return 1;
}
// Keep sector erases out of the running instrument. At startup only,
// recycle a retired journal after two newer checked records exist on
// the active side. Never erase a foreign sector or the last good copy.
static int prefs_verified(const PreferenceLog *log){
    PreferenceRecord r;
    return log->generation && prefs_read(log->side,log->slot,&r) &&
        prefs_record_valid(&r) && r.generation==log->generation &&
        same_bytes(&r.prefs,&log->saved,sizeof r.prefs);
}
static void setup_boot(void){
    if(prefs_scan(&prefs_log)){
        unsigned active=prefs_log.side,retired=active^1u;
        if(!prefs_log.foreign[retired] && prefs_log.next[retired]==PREF_COUNT &&
           prefs_log.verified[retired] && prefs_log.verified[active]>=2 &&
           prefs_verified(&prefs_log) && prefs_erase(retired)){
            prefs_log.next[retired]=prefs_log.verified[retired]=0;
        }
    }else prefs_log=(PreferenceLog){0};
    Preferences p=preferences();
    if(prefs_log.generation)p=prefs_log.saved;
    else if(valid(&prefs_log.saved.basic))p.basic=prefs_log.saved.basic;
    prefs_log.saved=p;
    cfg=p.basic;preferred_tempo=cfg.tempo;
    pc_enabled=p.pc;pc_factory=p.factory;fx_lock=p.fx_lock;seq_lock=p.seq_lock;
    filter_patch.on=p.classic;envelope_speed=p.speed;send_sequence=p.output;
    program_reset();apply();
    chosen=cursor=cfg.click;
    dirty=setup_failed=setup_written=0;
    setup_activity=fm1_ms;
}
static int safe_sector(void){
    return prefs_log.readable && !prefs_log.foreign[0];
}
static void setup_changed(void){
    Preferences now=preferences();
    dirty=!same_bytes(&now,&prefs_log.saved,sizeof now);
    setup_activity=last_change=fm1_ms;
    setup_failed=0;
    status=0;
}
static int setup_busy(void){
#if !defined(DINGHY_HOST) && FELUCCA_UAC
    if(uac.alt && usb.config && uac.flowing)return 1;
#endif
    return save_inputs() || !quiet() || click_left || record_mode || seq_owned ||
        seq_request || was_playing || mk_back[3] || trs_lost || fm1_in.buttons ||
        nav.page==SAVE || nav.page==DISCARD || library_ui_state || save_pause ||
        panic_seen!=mono.panic;
}
static int setup_ready(int automatic){
    if(!automatic)return save_idle();
    return !setup_busy() && cloud_done==cloud_posted && silent_blocks>=440u &&
        fm1_ms-setup_activity>=PREF_SETTLE && fm1_ms-last_change>=PREF_SETTLE &&
        fm1_ms-last_entry>=PREF_SETTLE && fm1_ms-midi_activity>=PREF_SETTLE;
}
static unsigned prefs_write(unsigned side,const Preferences *now,int automatic){
    PreferenceLog *log=&prefs_log;
    unsigned slot=log->next[side];
    PreferenceRecord check;
    if(log->foreign[side] || slot>=PREF_COUNT)return 3;
    if(!prefs_read(side,slot,&check) || !uniform(&check,sizeof check,255))return 4;
    PreferenceRecord record={.magic=PREF_MAGIC,.generation=next_generation(log->generation),
                             .prefs=*now,.version=2};
    record.crc=bank_crc_n(&record,sizeof record-4);
    if(!setup_ready(automatic))return 2;
    // Never program a questionable page twice. Resolve a lost acknowledgement
    // from the actual bytes before advancing the active generation.
    ++log->next[side];
    prefs_append(side,slot,&record);
    if(!prefs_read(side,slot,&check)){log->readable=0;return 4;}
    if(!prefs_record_valid(&check) || !same_bytes(&record,&check,sizeof check))return 4;
    ++log->verified[side];
    log->generation=record.generation;log->side=side;log->slot=slot;log->saved=*now;
    dirty=setup_failed=0;setup_written=1;setup_last_write=fm1_ms;
    return 1;
}
static unsigned prefs_commit(int automatic,int initialize){
    if(!setup_ready(automatic))return 2;
    Preferences now=preferences();
    if(!prefs_valid(&now))return 4;
    PreferenceLog *log=&prefs_log;
    if(!log->readable)return 4;
    if(!safe_sector() && !initialize)return 3;
    if(log->generation && safe_sector() && same_bytes(&now,&log->saved,sizeof now)){
        dirty=setup_failed=0;return 1;
    }
    unsigned side=log->side;
    if(log->foreign[0]){
        // Owner-confirmed only. For a mixed sector, first checkpoint the
        // previous valid settings elsewhere, including a legacy v1 setup.
        if(!side && (log->generation || valid(&log->saved.basic))){
            Preferences keep=log->saved;
            unsigned result=prefs_write(1,&keep,0);
            if(result!=1)return result;
            dirty=!same_bytes(&keep,&now,sizeof now);
        }
        side=0;
    }else if(log->next[side]>=PREF_COUNT){
        side^=1u;
        if(log->foreign[side])return 3;
    }
    if(log->foreign[side] || log->next[side]>=PREF_COUNT){
        // A very long session can fill both journals. Only an explicit
        // manual SAVE may rotate them here. The idle writer never erases.
        if(automatic)return 3;
        if(log->generation && (side==log->side || !prefs_verified(log)))return 4;
        if(!setup_ready(0))return 2;
        if(!prefs_erase(side))return 4;
        log->next[side]=log->verified[side]=log->foreign[side]=0;
    }
    return prefs_write(side,&now,automatic);
}
static uint32_t store_setup(void){
    return prefs_commit(0,0);
}
static unsigned initialize_setup(void){
    PreferenceLog scanned;
    if(!prefs_scan(&scanned))return 4;
    if(!prefs_log.readable)return 4; // require a clean boot scan before reclamation
    if(!scanned.generation && valid(&scanned.saved.basic)){
        Setup legacy=scanned.saved.basic;
        scanned.saved=prefs_log.saved;
        scanned.saved.basic=legacy;
    }
    prefs_log=scanned;
    return prefs_commit(0,1);
}
static void setup_tick(void){
    if(!dirty || setup_failed || !safe_sector())return;
    if(setup_busy()){setup_activity=fm1_ms;return;}
    if(setup_written && fm1_ms-setup_last_write<10000u)return;
    if(!setup_ready(1))return;
    unsigned result=prefs_commit(1,0);
    if(result==3 || result==4)setup_failed=1;
}
