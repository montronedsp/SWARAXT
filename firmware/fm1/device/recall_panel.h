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
    if(cfg.tempo!=s->tempo){cfg.tempo=s->tempo;clk_tempo=s->tempo;dirty=1;}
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
        if(!fx_lock)pair.motion.fx=s.fx;
        destination[0]=i-SOUND_ROM;
    }else if(i && i<=FACTORY_COUNT)recall_xt(i);
    else factory_sound(i?i-FACTORY_COUNT:0);
    if(allow_sequence && !seq_lock && has_sequence(i) && may_replace_sequence()){
        if(i==9){
            SequenceImage arp=rom_sequence(2);arp.tempo=120;
            install_sequence(&arp);
        }else install_sequence(&s.sequence);
    }
    ++panel_revision;
    return 5;
}
