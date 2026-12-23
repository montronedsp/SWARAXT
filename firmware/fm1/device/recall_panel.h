/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
static int has_sequence(unsigned i){
    return i==9 || (i>=SOUND_ROM && i<SOUND_ROM+SOUNDS && users[i-SOUND_ROM].linked);
}
static int may_replace_sequence(void){
    return !sequence_busy() && !any_midi() && !midi_sustain && !record_mode;
}
static void install_sequence(const SequenceImage *s){
    pattern=s->song.data;restore_lane(s->pitch);song_name=s->song.name;
    if(cfg.tempo!=s->tempo){
        cfg.tempo=s->tempo;clk_tempo=s->tempo;
#ifndef SWARA_F12_RC
        dirty=1;
#endif
    }
    pattern_dirty=undo_valid=step_cursor=step_keys=0;
}
static SequenceImage rom_sequence(unsigned i){
    SequenceImage s={.pitch={.play=2},.song={seq_rom[i],INIT_PATTERN},.tempo=cfg.tempo};
    if(i==1)for(int j=0;j<16;j++)s.song.data.cell[j]=(Cell){60,SEQ_REST,96,0};
    if(i==2){s.pitch.play=1;s.song.data.direction=1;s.song.data.octaves=2;}
    return s;
}
static int load_sequence(unsigned i){
    SequenceImage s;
    if(i<SEQ_ROM)s=rom_sequence(i);
    else if(!read_entry(1,i-SEQ_ROM,&s))return 3;
    if(!may_replace_sequence())return 11;
    install_sequence(&s);
    if(i>=SEQ_ROM)destination[1]=i-SEQ_ROM;
    return 5;
}
// Both panel and MIDI use stable IDs. Never defer a companion to a later
// transport stop. Recheck ownership after the foreground flash read.
static int load_sound(unsigned i,int allow_sequence){
    SoundImage s;
    if(i>=SOUND_ROM){
        if(!read_entry(0,i-SOUND_ROM,&s))return 3;
        recall(&s.patch);pair.motion.tone=s.tone;
        if(!fx_lock){
            pair.motion.fx=s.fx;
#ifdef SWARA_F12_RC
            const SoundEffects *saved=user_effects+(i-SOUND_ROM);
            if(saved->mode!=MODE_UNSAVED){
                space=saved->clouds;
                delay_legacy=saved->mode==MODE_LEGACY;
            }
#endif
        }
        destination[0]=i-SOUND_ROM;
    }else if(i && i<=FACTORY_COUNT)recall_xt(i);
    else factory_sound(i?i-FACTORY_COUNT:0);
    if(allow_sequence && !seq_lock && (i==9 || (i>=SOUND_ROM && s.linked)) && may_replace_sequence()){
        if(i==9){
            SequenceImage arp=rom_sequence(2);arp.tempo=120;
            install_sequence(&arp);
        }else install_sequence(&s.sequence);
    }
    ++panel_revision;
    return 5;
}
static void program_message(unsigned src,unsigned st,unsigned key,unsigned value){
    if(!pc_enabled || src<1 || src>2 || key>=128 || value>=128)return;
#ifdef SWARA_F12_RC
    if((st&240)==0xc0 && library_ui_state)library_ui_close();
#endif
    ProgramBank *b=&pc_bank[src-1][st&15];
    if((st&240)==0xb0){
        if(!key)b->msb=value+1;
        if(key==32)b->lsb=value;
        return;
    }
    if(nav.page==SAVE || nav.page==DISCARD || b->lsb || b->msb>2)return;
    unsigned factory=b->msb?b->msb-1:pc_factory;
    if(factory?key>=SOUND_ROM:!users[key].name.text[0])return;
    pc_pending=1;pc_id=factory?key:SOUND_ROM+key;pc_port=src;
}
static void program_apply(void){
    if(!pc_pending)return;
    pc_pending=0;
    if(!pc_enabled || nav.page==SAVE || nav.page==DISCARD || (pc_port==2 && trs_lost))return;
    // At most one read per foreground drain. A dirty sequence is never
    // silently replaced by remote control. A PC intentionally selects sound.
    int result=load_sound(pc_id,!pattern_dirty);
    if(result==5 && nav.page!=LOAD)browse[0]=pc_id;
    status=result;
}
static void seek_empty(int delta){
    if(kind==2 || sequence_prompt || !delta)return;
    int count=kind?SONGS:SOUNDS;
    const Entry *list=kind?songs:users;
#ifndef SWARA_F12_RC
    unsigned stride=kind?8:16;
#endif
    status=0;overwrite=0;++panel_revision;
    for(int j=1;j<=count;j++){
        unsigned n=wrap_index(destination[kind]+(delta<0?-j:j),count);
#ifdef SWARA_F12_RC
        if(!list[n].name.text[0] && !group_needs_init(kind,n)){
#else
        if(!list[n].name.text[0] && !(protected_slots&(1u<<(n/stride)))){
#endif
            destination[kind]=n;
#ifdef SWARA_F12_RC
            sequence_default();
#endif
            return;
        }
    }
    status=12;
}
static void user_number(char *s,unsigned type,unsigned index){
    s[0]=type?'S':'U';s[1]='0'+index/100;s[2]='0'+index/10%10;s[3]='0'+index%10;s[4]=0;
}
