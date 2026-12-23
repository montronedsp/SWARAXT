/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "library.h"
#ifdef SWARA_F12_RC
#include "preferences.h"
#endif
static uint8_t kind,destination[2],letter,overwrite;
static Label draft;
#ifdef SWARA_F12
static uint8_t sequence_prompt,sequence_answer,confirm_sequence;
#else
enum { SOUNDS=16,SONGS=8 };
#endif
#ifdef SWARA_F06
enum { SOUND_ROM=3+FACTORY_COUNT, SEQ_ROM=3 };
static const Label seq_rom[]={{"INIT"},{"RESTS"},{"SEQ MOTION"}};
#ifdef SWARA_F07
// Factory IDs follow the compiled ROM. User slots are always relative to SOUND_ROM.
// Browser positions are Shruthi, Extra, MontroneDSP, INIT, FM-1, User.
static uint8_t browse[2]={SOUND_ROM+SOUNDS-1,0};
#ifdef SWARA_F11
// Keep INIT and writable slot IDs stable. Move Follow!
// to the end of the read-only list and override its two FM-1 panel values.
enum { FLO_BASS=12, FOLLOW=13, LAST_EXTRA=FACTORY_COUNT-FOLLOW };
static void recall_xt(unsigned id){
    const Factory *f=&programs[id-1];
    recall(&f->sound);
    pair.motion.tone=f->tone;
    if(id==FOLLOW){filter_patch.res=30;pair.motion.depth_env=12;}
    loaded_program=id;
}
static void factory_boot(void){
    recall_xt(FLO_BASS);
    browse[0]=FLO_BASS;
}
static unsigned sound_position(unsigned id){
    if(id>=SOUND_ROM)return id;
    if(id==FOLLOW)return SOUND_ROM-1;
    if(id==FLO_BASS)return 0;
    if(id>FACTORY_COUNT)return id-1;
    if(id>FOLLOW)return id-FOLLOW;
    return id?id+LAST_EXTRA:FACTORY_COUNT-1;
}
static unsigned sound_at(unsigned position){
    if(position>=SOUND_ROM)return position;
    if(position==SOUND_ROM-1)return FOLLOW;
    if(!position)return FLO_BASS;
    if(position<LAST_EXTRA+1)return position+FOLLOW;
    if(position<FACTORY_COUNT-1)return position-LAST_EXTRA;
    return position==FACTORY_COUNT-1?0:position+1;
}
// The bank counter counts only XT sounds, excluding the three FM-1 entries.
static unsigned xt_number(unsigned id){
    return id==FOLLOW?FACTORY_COUNT:sound_position(id)+1;
}
static unsigned group_index(unsigned id){
    return id==0?3:id<=11?2:id<=51?0:id<=FACTORY_COUNT?1:id<SOUND_ROM?4:5;
}
#else
static unsigned sound_position(unsigned id){
    if(id>=12 && id<=FACTORY_COUNT)return id-12;
    if(id>=1 && id<=11)return id+45;
    return id==0?FACTORY_COUNT:id;
}
static unsigned sound_at(unsigned position){
    if(position<46)return position+12;
    if(position<FACTORY_COUNT)return position-45;
    return position==FACTORY_COUNT?0:position;
}
static unsigned group_index(unsigned i){
    unsigned position=sound_position(i);
    return position<40?0:position<46?1:position<57?2:position==57?3:position<SOUND_ROM?4:5;
}
static unsigned xt_number(unsigned id){return sound_position(id)+1;}
#endif
static void group_jump(int delta){
    static const uint8_t first[]={12,52,1,0,1+FACTORY_COUNT,SOUND_ROM};
    int g=(int)group_index(browse[0])+delta;
#ifdef SWARA_F11
    // Follow! keeps its Shruthi credit but sits between FM-1 and User.
    if(browse[0]==FOLLOW && delta)g=(delta>0?4:5)+delta;
#endif
    browse[0]=first[(g%6+6)%6];
}
#else
static uint8_t browse[2];
static unsigned sound_position(unsigned id){return id;}
static unsigned group_index(unsigned i){
    return i==0?0:i<=11?1:i<=51?2:i<=FACTORY_COUNT?3:i<SOUND_ROM?4:5;
}
static void group_jump(int delta){
    static const uint8_t first[]={0,1,12,52,1+FACTORY_COUNT,SOUND_ROM};
    int g=(int)group_index(browse[0])+delta;
    browse[0]=first[(g%6+6)%6];
}
#endif
#else
static uint8_t browse[2];
enum { SOUND_ROM=3, SEQ_ROM=2 };
static const Label seq_rom[]={{"INIT"},{"RESTS"}};
#endif
static unsigned wrap_index(int index,int n){int r=index%n;return r<0?r+n:r;}
static int song_page(int p){return (p>=ARP && p<GLOBAL) || (p>=LOAD && p<=DISCARD);}
static int pattern_page(int p){return p>=ARP && p<GLOBAL;}
static Label user_label(void){
    if(kind==2)return (Label){"SETUP"};
#ifdef SWARA_F12
    return kind?songs[destination[1]].name:users[destination[0]].name;
#else
    return kind?bank.song[destination[1]].name:bank.patch[destination[0]].name;
#endif
}
static Label candidate(void){
    int i=browse[kind];
#ifdef SWARA_F12
    if(kind)return i<SEQ_ROM?seq_rom[i]:songs[i-SEQ_ROM].name;
    if(i>=SOUND_ROM)return users[i-SOUND_ROM].name;
#else
    if(kind)return i<SEQ_ROM?seq_rom[i]:bank.song[i-SEQ_ROM].name;
    if(i>=SOUND_ROM)return bank.patch[i-SOUND_ROM].name;
#endif
#ifdef SWARA_F06
    if(i && i<=FACTORY_COUNT)return programs[i-1].sound.name;
    if(i)i-=FACTORY_COUNT;
#endif
    return builtins[i];
}
#ifdef SWARA_F12_RC
static void sequence_default(void){
    if(!kind)sequence_answer=(users[destination[0]].linked || pattern_dirty)?2:1;
}
static unsigned pending_reason(void){
    unsigned reason=storage_reason();
    if(reason)return reason;
    if(kind==2)return setup_ready(0)?SAVE_READY:SAVE_SETTLE;
    if(save_pause)return save_reason();
    return tail_settled()?SAVE_READY:SAVE_TAIL;
}
static void save_tick(void){
    if(!save_pending || nav.page!=SAVE)return;
    if(pending_reason()){
        if(save_pending==2){save_pending=1;++panel_revision;}
        return;
    }
    // Drain already silent wet workers before a multi-page erase/program.
    // A normal Setup append needs no pause. Explicit full-log recycling does.
    int recycle=kind==2 && prefs_log.next[0]>=PREF_COUNT && prefs_log.next[1]>=PREF_COUNT;
    if((kind!=2 || recycle) && !save_pause && (filter_patch.on || space.on || fx_busy || cloud_busy)){
        pause_for_save();
        return;
    }
    if(save_pending==1){save_pending=2;++panel_revision;return;}
    unsigned result=kind==2?store_setup():save_entry(kind,destination[kind],draft,sequence_answer==2);
    if(result==2){save_pending=1;++panel_revision;return;}
    cancel_save();
    if(result==1){
        if(kind<2)browse[kind]=destination[kind]+(kind?SEQ_ROM:SOUND_ROM);
        page_to(HOME);
    }
    status=result;overwrite=0;++panel_revision;
}
#endif
static void begin_name(void){
    draft=kind?song_name:patch_name;
    for(int i=0;i<10;i++)if(!draft.text[i])draft.text[i]=' ';
    letter=overwrite=0;
#ifdef SWARA_F12
    sequence_prompt=sequence_answer=0;
#ifdef SWARA_F12_RC
    sequence_default();
#endif
#endif
}
static void begin_save(void){
    kind=family(nav.page)==B_GLO?2:pattern_page(nav.page) || ((nav.page==LOAD || nav.page==DISCARD) && kind==1);
    begin_name();page_to(SAVE);
#if defined(SWARA_F09) && !defined(SWARA_F12_RC)
    if(save_reason()==SAVE_PREPARE)pause_for_save();
#endif
}
static void browse_move(int delta){
    if(nav.page!=LOAD){
        kind=0; // PRESETS always opens the sound list with the pattern locked.
        page_to(LOAD);
    }
#ifdef SWARA_F07
    if(!kind)browse[0]=sound_at(wrap_index((int)sound_position(browse[0])+delta,SOUND_ROM+SOUNDS));
    else
#endif
    browse[kind]=wrap_index(browse[kind]+delta,kind?SEQ_ROM+SONGS:SOUND_ROM+SOUNDS);
    status=0;++panel_revision;
}
#ifdef SWARA_F07
static int random_low=-12,random_high=12,random_kind=RANDOM_ALL;
static void change_mode(unsigned mode){
    step_only=mode==0;
    arp_enabled=mode==1;
}
static void exchange_pattern(void){
    if(!undo_valid)return;
    PitchLane old=lane_state();restore_lane(undo_pitch);undo_pitch=old;
    Pattern swap=pattern;pattern=undo_pattern;undo_pattern=swap;
    pattern_dirty=1;last_change=fm1_ms;
}
static void edit_pitch(int j,int delta,int coarse){
    if(!delta)return;
    if(live_pitch.type&1){
        int units=live_pitch.cv[j];
        if(coarse)units=bounded(units+delta*1024,0,127*1024);
        else units=(bounded((units*100+512)/1024+delta,0,12700)*1024+50)/100;
        live_pitch.cv[j]=units;
    }else if(live_pitch.type==SCALE_PITCH)
        live_pitch.degree[j]=bounded(live_pitch.degree[j]+delta,-512,512);
    else pattern.cell[j].note=vary(pattern.cell[j].note,delta,127);
}
static void signed_number(char *s,int v){
    if(v<0){*s++='-';v=-v;}
    number(s,v);
}
static const char *pitch_label(void){
    static const char *const name[]={"NOTE","CV","DEG","Q CV"};
    return name[live_pitch.type];
}
static void pitch_value(char *s,int j){
    if(live_pitch.type&1){
        int fixed=(live_pitch.cv[j]*100+512)/1024;
        s=number(s,fixed/100);
        *s++='.';*s++='0'+fixed/10%10;*s++='0'+fixed%10;*s=0;
    }else if(live_pitch.type==SCALE_PITCH)signed_number(s,live_pitch.degree[j]);
    else number(s,pattern.cell[j].note);
}
#endif
#ifdef SWARA_F12
#include "recall_panel.h"
#endif
static void song_confirm(void){
    int p=nav.page;
    status=0;++panel_revision;
#ifdef SWARA_F12_MODES
    if(p==FX && !space_page && delay_program(pair.motion.fx.program)){
        delay_legacy^=1;
#ifdef SWARA_F12_RC
        sound_dirty=1;last_change=fm1_ms;
#endif
        return;
    }
#endif
    if(p==STEPS){
        if(!record_mode)step_keys^=1;
    }else if(p==ARP){
#ifdef SWARA_F07
        remember_pattern();
        change_mode(arp_enabled?2:1);pattern_dirty=1;last_change=fm1_ms;
#else
        arp_enabled^=1;
#endif
        if(!arp_enabled && clk_run && !clk_ext_lock)clock_stop();
#ifdef SWARA_F07
    }else if(p==RANDOMIZE){
        static EditRandom rng;
        static int seeded;
        if(!seeded){rng=(EditRandom){(uint16_t)fm1_ms,(uint16_t)clk_frames,(uint16_t)(clk_frames>>16)};seeded=1;}
        remember_pattern();
        random_pattern(&pattern,&live_pitch,&rng,random_kind,random_low,random_high);
        pattern_dirty=1;last_change=fm1_ms;
    }else if(p==PLAYMODE){
        exchange_pattern();
#else
    }else if(p==PLAYMODE && undo_valid){
        Pattern swap=pattern;pattern=undo_pattern;undo_pattern=swap;
        pattern_dirty=1;last_change=fm1_ms;
#endif
    }else if(p==SAVE){
#ifdef SWARA_F12_RC
        if(save_pending)return;
        if(kind<2){
            unsigned g=destination[kind]/(kind?4:8);
            if(unreadable_groups&(1u<<g)){
                // A failed previous scan can have hidden an occupied slot.
                // Re-index and show its real name before taking consent.
                if(storage_reason()){status=2;return;}
                rescan_group(g);sequence_default();overwrite=0;
                status=(unreadable_groups&(1u<<g))?4:0;
                return;
            }
            if(group_needs_init(kind,destination[kind])){status=3;return;}
            if(!overwrite && user_label().text[0]){overwrite=1;return;}
            freeze_entry(&pending_image,kind,draft,sequence_answer==2);
        }
        overwrite=0;save_pending=1;
#else
#ifdef SWARA_F09
        unsigned reason=save_reason();
        if(reason){
            if(reason==SAVE_TAIL || reason==SAVE_PREPARE)pause_for_save();
            overwrite=0;status=2;++panel_revision;return;
        }
#endif
#ifdef SWARA_F12
        if(!kind && !sequence_prompt){sequence_prompt=1;return;}
        if(!kind && !sequence_answer)return;
#endif
        if(!overwrite && kind!=2 && user_label().text[0]){overwrite=1;++panel_revision;return;}
        unsigned result=2;
#ifdef SWARA_F12
        if(save_idle())result=kind==2?store_setup():save_entry(kind,destination[kind],draft,sequence_answer==2);
#else
        if(save_idle())result=kind==2?store_setup():write_record(kind,destination[kind],draft);
#endif
        if(result==1){
            if(kind<2)browse[kind]=destination[kind]+(kind?SEQ_ROM:SOUND_ROM);
            page_to(HOME);
        }
        status=result;overwrite=0;
#endif
    }else if(p==LOAD || p==DISCARD){
        Label name=candidate();
        if(!name.text[0]){status=10;return;}
#ifdef SWARA_F12
        unsigned id=browse[kind];
        int companion=!kind && !seq_lock && has_sequence(id) && may_replace_sequence();
        if(kind && !may_replace_sequence()){status=11;return;}
        if(p==LOAD){
            confirm_sequence=companion;
            if((kind?pattern_dirty:sound_dirty) || (companion && pattern_dirty)){
                page_to(DISCARD);return;
            }
        }
        int result=kind?load_sequence(id):load_sound(id,confirm_sequence);
        if(result!=5){status=result;return;}
#else
#ifdef SWARA_F07
        int with_seq=!kind && !seq_lock && browse[0] && browse[0]<=FACTORY_COUNT;
        if(with_seq && (clk_run || clk_req || mono.count || any_midi() || fm1_in.notes)){status=11;return;}
        if(p==LOAD && with_seq && pattern_dirty){page_to(DISCARD);return;}
#endif
        if(kind && (clk_run || clk_req || mono.count || any_midi() || fm1_in.notes)){status=11;return;}
        if(p==LOAD && (kind?pattern_dirty:sound_dirty)){page_to(DISCARD);return;}
        unsigned i=browse[kind];
        if(kind){
            pattern=i<SEQ_ROM?(Pattern)INIT_PATTERN:bank.song[i-SEQ_ROM].data;
#ifdef SWARA_F07
            restore_lane(i<SEQ_ROM?(PitchLane){.type=MIDI_PITCH,.play=2}:bank.pitch[i-SEQ_ROM]);
            if(i==2)change_mode(1);
#endif
            if(i==1)for(int j=0;j<16;++j)pattern.cell[j]=(Cell){60,SEQ_REST,96,0};
            song_name=name;pattern_dirty=undo_valid=step_cursor=0;
            if(i>=SEQ_ROM)destination[1]=i-SEQ_ROM;
#ifdef SWARA_F06
            if(i==2){pattern.direction=1;pattern.octaves=2;arp_enabled=1;}
#endif
        }else if(i>=SOUND_ROM){
            unsigned u=i-SOUND_ROM;
            destination[0]=u;recall(&bank.patch[u]);
#ifdef SWARA_F06
            pair.motion.tone=bank.tone[u];
#ifdef SWARA_F08
            pair.motion.fx=bank.fx[u];
#endif
#endif
        }else{
#ifdef SWARA_F06
            if(i && i<=FACTORY_COUNT){
#ifdef SWARA_F11
                recall_xt(i);
#else
                const Factory *f=&programs[i-1];
                recall(&f->sound);pair.motion.tone=f->tone;loaded_program=i;
#endif
#ifdef SWARA_F07
                if(with_seq){
                    pattern=(Pattern)INIT_PATTERN;restore_lane((PitchLane){.type=MIDI_PITCH,.play=2});
                    if(i==9){pattern.direction=1;pattern.octaves=2;change_mode(1);}
                    cfg.tempo=120;cfg.internal=0;
                    song_name=seq_rom[i==9?2:0];pattern_dirty=undo_valid=step_cursor=0;
                }
#endif
            }else factory_sound(i?i-FACTORY_COUNT:0);
#else
            factory_sound(i);
#endif
        }
#endif
        page_to(HOME);status=5;
    }
}
static void recorder(void){
    if(nav.page!=STEPS && nav.page!=CLOCK){
        nav.last[B_SEQ]=STEPS-first[B_SEQ];page_to(STEPS);return;
    }
    step_keys=0;
    record_mode=record_mode?0:nav.page==STEPS?1:2;
    status=0;++panel_revision;
}
static void song_edit(int p,int select,const int *d){
    if(!(select || d[0] || d[1] || d[2] || d[3]))return;
    status=0;++panel_revision;
    if(p==LOAD){
        kind=vary(kind,d[0],1);browse_move(select+d[1]);
#ifdef SWARA_F06
        if(!kind && d[2])group_jump(d[2]);
#ifdef SWARA_F12
        if(d[3])browse_move((kind?8:browse[0]>=SOUND_ROM?16:10)*d[3]);
#else
        if(!kind && d[3])browse_move(10*d[3]);
#endif
#endif
    }else if(p==SAVE){
#ifdef SWARA_F12_RC
        cancel_save();
#endif
        overwrite=0;
#ifdef SWARA_F12
        if(sequence_prompt){
            int choice=select?select:d[0];
            if(choice)sequence_answer=choice>0?2:1;
            return;
        }
#endif
        if(d[0]){kind=vary(kind,d[0],2);begin_name();}
        if(kind==2)return;
#ifdef SWARA_F12_RC
        if(select || (kind && d[1])){
            destination[kind]=wrap_index(destination[kind]+select+(kind?d[1]:0),kind?SONGS:SOUNDS);
            sequence_default();
        }
        if(!kind && d[1])sequence_answer=d[1]>0?2:1;
#else
        destination[kind]=wrap_index(destination[kind]+select+d[1],kind?SONGS:SOUNDS);
#endif
        letter=wrap_index(letter+d[2],10);
        if(d[3])draft.text[letter]=alphabet[wrap_index((int)name_glyph(draft.text[letter])+d[3],sizeof alphabet-1)];
    }else if(pattern_page(p)){
        Pattern before=pattern;
#ifdef SWARA_F07
        PitchLane previous=lane_state();
        if(p==RANDOMIZE){
            random_kind=vary(random_kind,select+d[0],4);
            random_low=limit(random_low+d[1],-48,0);
            random_high=limit(random_high+d[2],0,48);
            if(d[3])exchange_pattern();
            return;
        }
#endif
        if(p==STEPS){
            step_cursor=wrap_index(step_cursor+select,16);
            Cell *a=&pattern.cell[step_cursor];
#ifdef SWARA_F07
            edit_pitch(step_cursor,d[0],0);
            static const uint8_t order[]={SEQ_REST,SEQ_NOTE,SEQ_TIE};
            a->event=order[vary(order[a->event],d[1],2)];
#else
            a->note=vary(a->note,d[0],127);
            a->event=vary(a->event,d[1],2);
#endif
            a->velocity=16*vary(a->velocity>>4,d[2],7);
            a->cc=vary(a->cc,d[3],15);
        }else if(p==ARP){
            pattern.direction=vary(pattern.direction,d[0],4);
            pattern.octaves=limit(pattern.octaves+d[1],1,4);
            pattern.rhythm=vary(pattern.rhythm,d[2],15);
            pattern.division=vary(pattern.division,d[3],11);
        }else if(p==CLOCK){
            if(d[0] && clk_ext())status=6;
            else if(d[0]){
                cfg.tempo=limit(cfg.tempo+d[0],40,240);
#ifdef SWARA_F12_RC
                preferred_tempo=cfg.tempo;
#endif
            }
            pattern.length=limit(pattern.length+d[1],1,16);
            pattern.division=vary(pattern.division,d[2],11);
            pattern.swing=vary(pattern.swing,d[3],127);
#ifdef SWARA_F07
        }else if(p==PITCHPAGE){
            live_pitch.tuning=vary(live_pitch.tuning,d[1],SCALE_COUNT-1);
            choose_pitch(&live_pitch,&pattern,vary(live_pitch.type,d[0],3));
            step_cursor=wrap_index(step_cursor+d[2]+select,16);
            edit_pitch(step_cursor,d[3],1);
        }else if(p==ROUTING){
            if(d[0])cfg.internal=d[0]>0;
#ifndef SWARA_F12
            if(d[1])seq_lock=d[1]>0;
#endif
            if(d[2])send_sequence=d[2]>0;
            pattern.mode=vary(pattern.mode,d[3],2);
        }else{
            if(d[0])change_mode(vary(previous.play,d[0],2));
#else
        }else{
            pattern.mode=vary(pattern.mode,d[0],2);
#endif
            pattern.gate=limit(pattern.gate+d[1],5,100);
            pattern.rotation=vary(pattern.rotation,d[2],15);
            pattern.groove=vary(pattern.groove,d[3],5);
        }
        int changed=!same_bytes(&before,&pattern,sizeof pattern);
#ifdef SWARA_F07
        PitchLane now=lane_state();
        changed|=!same_bytes(&previous,&now,sizeof now);
        if(changed)undo_pitch=previous;
#endif
        if(changed){
            undo_pattern=before;undo_valid=pattern_dirty=1;last_change=fm1_ms;
        }
    }
}
static void draw_steps(unsigned head){
    cv_begin(240,58,INK);
#ifdef SWARA_F12_RC
    char step[4];number(step,step_cursor+1);
    cv_text(6,0,&FONT_S,song_name.text,C_WHITE);
    center(107,0,78,&FONT_S,arp_enabled?"ARP ON":step_only?"STEP":"SEQ",AMBER);
    center(188,0,50,&FONT_S,step,C_WHITE);
    const int top=17,note_y=33,mark_h=35,velocity_shift=4;
#else
    const int top=1,note_y=29,mark_h=51,velocity_shift=3;
#endif
    for(unsigned i=0;i<16;++i){
        int x=8+i*14;
        Cell a=pattern.cell[i];
        int active=((i+16-pattern.rotation)&15)<pattern.length;
        int marked=i==step_cursor;
        uint16_t c=marked?INK:active?C_WHITE:RGB(146,146,136);
        if(marked)cv_rect(x,top,13,mark_h,AMBER);
        if(!active){for(int j=0;j<5;j++){cv_rect(x+4+j,top+2+j,1,1,c);cv_rect(x+8-j,top+2+j,1,1,c);}}
        if(a.event==SEQ_NOTE){
            int h=4+(a.velocity>>velocity_shift);
            cv_rect(x+3,note_y-h,7,h,c);
        }else if(a.event==SEQ_REST)cv_rect(x+2,note_y-7,9,2,c);
        else{cv_rect(x+1,note_y-10,6,2,c);cv_rect(x+6,note_y-8,6,2,c);}
        cv_rect(x+3,49-a.cc,7,1+a.cc,marked?INK:AMBER);
        if(i==head)cv_rect(x,54,13,4,C_WHITE);
    }
    cv_blit(0,70);
}
static void song_screen(int force,int p,unsigned run,unsigned ext){
    static unsigned old=~0u,revision,head=255,last;
    unsigned next=playhead;
    unsigned key=p|(run<<5)|(ext<<6)|(status<<7)|(record_mode<<12)|(step_keys<<14)|
        (arp_enabled<<15)|(sound_dirty<<16)|(pattern_dirty<<17)|(filter_trip?1u<<18:0);
#ifdef SWARA_F09
#ifdef SWARA_F12_RC
    unsigned reason=p==SAVE && save_pending?pending_reason():SAVE_READY;
#else
    unsigned reason=p==SAVE?save_reason():SAVE_READY;
#endif
    key|=(reason<<19);
#endif
#ifdef SWARA_F12_RC
    key|=dirty<<24 | (unsigned)setup_failed<<25;
#endif
    if(!force && old==key && revision==panel_revision){
        if(pattern_page(p) && next!=head && fm1_ms-last>=50){
            head=next;last=fm1_ms;draw_steps(head);
        }
        return;
    }
#ifdef SWARA_F12_RC
    int new_heading=force || (old&31u)!=(unsigned)p;
#endif
    head=next;last=fm1_ms;old=key;revision=panel_revision;
    static const char *const divs[]={"1/1","1/2","1/2T","1/4","1/4T","1/8","1/8T","1/16","1/16T","1/32","1/32T","1/64"};
    static const char *const dirs[]={"Up","Down","UpDn","Rand","Order"};
    static const char *const modes[]={"Free","Note","Jam"};
    static const char *const grooves[]={"Swing","Shuf","Push","Lag","Human","Monkey"};
    static const char *const events[]={"Note","Rest","Tie"};
    static const char *const types[]={"Sound","Seq","Setup"};
    char buf[4][8]={{0}},bpm[5];
    const char *labels[4]={"--","--","--","--"};
    const char *v[4]={buf[0],buf[1],buf[2],buf[3]};
    const char *tip="";
    number(bpm,cfg.tempo);
    cv_begin(240,30,AMBER);
#ifdef SWARA_F12_RC
    if(filter_trip)cv_text(6,7,&FONT_S,"LOAD LIMIT",INK);
    else page_section(p);
#else
    cv_text(6,7,&FONT_S,pages[p],INK);
#endif
    if(pattern_page(p)?pattern_dirty:kind==2?dirty:kind?pattern_dirty:sound_dirty)cv_text(95,7,&FONT_S,"*",INK);
#ifdef SWARA_F12_RC
    if(dirty && !filter_trip)cv_text(83,7,&FONT_S,setup_failed || !safe_sector()?"!":"G",INK);
#endif
    center(110,7,60,&FONT_S,ext?"EXT":bpm,INK);
    center(174,7,66,&FONT_S,run?"PLAY":"STOP",INK);cv_blit(0,0);
#ifdef SWARA_F12_RC
    if(new_heading)page_heading(page_titles[p]);
#else
    cv_begin(240,40,INK);
#endif
    if(pattern_page(p)){
#ifndef SWARA_F12_RC
        char num[5];number(num,step_cursor+1);
        cv_text(6,12,&FONT_S,song_name.text,C_WHITE);
        center(107,12,78,&FONT_S,arp_enabled?"ARP ON":step_only?"STEP":"SEQ",AMBER);
        center(188,12,50,&FONT_S,num,C_WHITE);cv_blit(0,30);
#endif
        draw_steps(head);
    }else{
        Label name=p==SAVE?draft:candidate();
        const char *prompt=p==DISCARD?(kind?"Discard seq edits?":
#ifdef SWARA_F07
#ifdef SWARA_F12
                confirm_sequence?"Replace sound + seq?":
#else
                !seq_lock && browse[0] && browse[0]<=FACTORY_COUNT?"Replace sound and seq?":
#endif
#endif
                "Discard sound edits?"):
#ifdef SWARA_F12_RC
            p==SAVE && !kind && overwrite && sequence_answer==1 && users[destination[0]].linked?
                "Replace + REMOVE seq?":
#elif defined(SWARA_F12)
            p==SAVE && sequence_prompt?(overwrite?
                (sequence_answer==1 && users[destination[0]].linked?"Replace + REMOVE seq?":"Overwrite sound?"):
                "SAVE WITH SEQUENCE?"):
#endif
            p==SAVE?(overwrite?"Overwrite slot?":kind==2?"Device settings":"Name / destination"):
#ifdef SWARA_F07
#ifdef SWARA_F12
            kind?"Sequence library":seq_lock?"Sound / SEQ LOCK":has_sequence(browse[0])?(may_replace_sequence()?"Sound + sequence":"Sound / keep playing"):"Sound only";
#else
            kind?"Sequence library":seq_lock?"Sound / SEQ LOCK":"Sound + XT sequence";
#endif
#else
            kind?"Sequence library":"Sound / SEQ LOCK";
#endif
#ifdef SWARA_F12_RC
        const int name_y=4,detail_y=22;
#else
        const int name_y=6,detail_y=32;
        center(0,12,240,&FONT_S,prompt,C_WHITE);cv_blit(0,30);
#endif
        cv_begin(240,58,INK);
        const char *entry=kind==2?"GLOBAL":name.text[0]?name.text:"Empty";
#ifdef SWARA_F06
        unsigned id=browse[0];
        int xt=p!=SAVE && !kind && id && id<=FACTORY_COUNT;
        if(xt)entry=programs[id-1].title;
#endif
        center(0,name_y,240,&FONT_S,entry,AMBER);
        if(p==SAVE && kind!=2){
            Label oldname=user_label();
#ifdef SWARA_F12_RC
            char slot[5];user_number(slot,kind,destination[kind]+1);
            center(0,detail_y,70,&FONT_S,slot,AMBER);
            center(70,detail_y,170,&FONT_S,oldname.text[0]?oldname.text:"Empty",C_WHITE);
#else
            center(0,detail_y,240,&FONT_S,oldname.text[0]?oldname.text:"Empty",C_WHITE);
#endif
        }
#ifdef SWARA_F06
        else if(xt){
#ifdef SWARA_F12_BANK
            char bank_id[]="SWARA XT    00 / 56";
#else
            char bank_id[]="SWARA XT    00 / 57";
#endif
#ifdef SWARA_F07
            unsigned display_id=xt_number(id);
#else
            unsigned display_id=id;
#endif
            bank_id[12]+=display_id/10;bank_id[13]+=display_id%10;
            center(0,detail_y,240,&FONT_S,bank_id,C_WHITE);
        }else if(kind==1 && browse[1]==2)center(0,detail_y,240,&FONT_S,"Down arp / 2 oct",C_WHITE);
#endif
        else if(kind!=2)center(0,detail_y,240,&FONT_S,browse[kind]<(kind?SEQ_ROM:SOUND_ROM)?"Read only":"User",C_WHITE);
#ifdef SWARA_F12_RC
        center(0,41,240,&FONT_S,prompt,C_WHITE);
#endif
        cv_blit(0,70);
    }
    if(p==STEPS){
        const Cell *a=&pattern.cell[step_cursor];
        labels[0]="NOTE";labels[1]="EVENT";labels[2]="VEL";labels[3]="CTRL";
        number(buf[0],a->note);v[1]=events[a->event];number(buf[2],a->velocity);number(buf[3],a->cc);
#ifdef SWARA_F07
        labels[0]=pitch_label();pitch_value(buf[0],step_cursor);
        number(buf[2],a->velocity>>4);labels[3]="VALUE";
#endif
        tip=record_mode?"REC STEP / KEYS NOTES":step_keys?"KEYS STEPS / SEL EXIT":"KEYS NOTES / SEL STEP";
    }else if(p==ARP){
        labels[0]="DIR";labels[1]="OCT";labels[2]="RHYTH";labels[3]="DIV";
        v[0]=dirs[pattern.direction];number(buf[1],pattern.octaves);
        if(pattern.rhythm==15)v[2]="Seq";else number(buf[2],pattern.rhythm+1);
        v[3]=divs[pattern.division];tip=arp_enabled?"SEL  Disable arp":"SEL  Enable arp";
    }else if(p==CLOCK){
        labels[0]="BPM";labels[1]="LEN";labels[2]="DIV";labels[3]="FEEL";
        v[0]=ext?"EXT":bpm;number(buf[1],pattern.length);v[2]=divs[pattern.division];number(buf[3],pattern.swing);
        tip=record_mode?(run?"REC LIVE / KEYS NOTES":"LIVE ARMED / PLAY"):"REC  Arm live entry";
    }else if(p==PLAYMODE){
        labels[0]="MODE";labels[1]="GATE";labels[2]="ROT";labels[3]="FEEL";
        v[0]=modes[pattern.mode];number(buf[1],pattern.gate);number(buf[2],pattern.rotation);v[3]=grooves[pattern.groove];
        tip=undo_valid?"SEL  Undo / Redo":"Pattern transport";
#ifdef SWARA_F07
        v[0]=step_only?"Step":arp_enabled?"Arp":"Seq";labels[3]="GROOVE";
    }else if(p==RANDOMIZE){
        static const char *const names[]={"Notes","Vel","Event","Value","All"};
        labels[0]="LANE";labels[1]="LOW";labels[2]="HIGH";labels[3]="EDIT";
        v[0]=names[random_kind];signed_number(buf[1],random_low);signed_number(buf[2],random_high);
        v[3]=undo_valid?"Undo":"--";tip="SEL  Randomize / Type 1";
    }else if(p==PITCHPAGE){
        static const char *const names[]={"Legacy","Linear","Scale","Quant"};
        labels[0]="MODE";labels[1]="TUNE";labels[2]="STEP";labels[3]=pitch_label();
        v[0]=names[live_pitch.type];number(buf[1],1+live_pitch.tuning);number(buf[2],1+step_cursor);
        pitch_value(buf[3],step_cursor);tip=scales[live_pitch.tuning].name;
    }else if(p==ROUTING){
        labels[0]="CLOCK";labels[1]="LOCK";labels[2]="MIDI";labels[3]="KEYS";
        v[0]=cfg.internal?"Int":"Auto";v[1]=seq_lock?"On":"Off";
#ifdef SWARA_F12
        labels[1]="--";v[1]="--";
#endif
        v[2]=!send_sequence?"Off":step_only || arp_enabled || live_pitch.type==1 || live_pitch.type==2?"Armed":"On";
        v[3]=modes[pattern.mode];tip="USB out / Note or Q CV";
#endif
    }else{
        for(int i=0;i<4;i++)v[i]="--";
        if(p!=DISCARD){
            labels[0]="TYPE";v[0]=types[kind];
            if(kind!=2){
                int rom=kind?SEQ_ROM:SOUND_ROM;
                int index=p==SAVE?destination[kind]:(int)browse[kind]-rom;
                labels[1]=index<0?"ROM":"SLOT";number(buf[1],index<0?index+rom+1:index+1);v[1]=buf[1];
#ifdef SWARA_F06
                if(p==LOAD && !kind){
                    #ifdef SWARA_F07
                    static const char *const groups[]={"Shruthi","Extra","MnDSP","Init","FM-1","User"};
#else
                    static const char *const groups[]={"Init","XT","Shruthi","Extra","FM-1","User"};
#endif
                    unsigned id=browse[0];
                    if(id && id<=FACTORY_COUNT){
                        labels[1]="FACT";
#ifdef SWARA_F07
                        number(buf[1],xt_number(id));
#else
                        number(buf[1],id);
#endif
                    }
                    else if(id>FACTORY_COUNT && id<SOUND_ROM)number(buf[1],id-FACTORY_COUNT+1);
                    else if(!id)number(buf[1],1);
                    labels[2]="BANK";v[2]=groups[group_index(id)];
                    labels[3]="JUMP";v[3]="+-10";
                }
#endif
#ifdef SWARA_F12
                if(index>=0){
                    user_number(buf[1],kind,index+1);v[1]=buf[1];
                    labels[1]=(kind?songs[index]:users[index]).name.text[0]?"USED":"EMPTY";
                    if(p==LOAD && !kind)v[3]="+-16";
                }
                if(kind && p==LOAD){labels[3]="JUMP";v[3]="+-8";}
#endif
                if(p==SAVE){
                    labels[2]="POS";number(buf[2],letter+1);v[2]=buf[2];
                    labels[3]="CHAR";buf[3][0]=draft.text[letter];v[3]=buf[3][0]==' '?"Space":buf[3];
                }
            }
        }
        tip=p==SAVE?"SAVE OK / HOME Back":p==LOAD?"SEL Load / HOME Back":"SEL Yes / HOME Back";
    }
#ifdef SWARA_F12_RC
    if(p==SAVE){
        if(!kind){labels[1]="SEQ";v[1]=sequence_answer==2?"Yes":"No";}
        tip=overwrite?"SEL Confirm / HOME Back":"SEL Save / HOME Back";
    }
#elif defined(SWARA_F12)
    if(p==SAVE && sequence_prompt){
        labels[0]="SEQ";v[0]=sequence_answer==2?"YES":sequence_answer==1?"NO":"?";
        labels[2]=labels[3]=v[2]=v[3]="--";
        tip=overwrite?"SEL Yes / HOME Cancel":sequence_answer?"SEL OK / HOME Cancel":"SELECT left NO right YES";
    }
#endif
    cv_begin(240,48,INK);
    const char *line=record_mode || step_keys?tip:status?messages[status]:tip;
#ifdef SWARA_F09
    if(p==SAVE && (!status || status==2)){
        static const char *const why[]={"","Reset load limit","Stop transport",
            "Stop MIDI clock","Release pedal","Release notes","MIDI pending",
            "Bypass loop first","SEL ends tails","SEL pauses audio",
            "Pausing audio","Wait after edit","STOP USB AUDIO","FLASH UNAVAILABLE"};
#ifdef SWARA_F12_RC
        line=save_pending==2?"SAVING":!save_pending?tip:
            reason==SAVE_KEYS?"RELEASE NOTES":reason==SAVE_MIDI || reason>=SAVE_TAIL ?
            (reason==SAVE_USB || reason==SAVE_STORAGE?why[reason]:"WAITING FOR IDLE"):
            reason?why[reason]:"WAITING FOR IDLE";
#else
        line=reason?why[reason]:tip;
#endif
    }
#endif
    center(0,4,240,&FONT_S,line,AMBER);
    const char *help=filter_trip?"LOAD LIMIT / FILTER":p==STEPS?"SELECT Step / REC":
        p==ARP?"SEQ edits user rhythm":p==CLOCK?"External locks BPM":p==PLAYMODE?"PLAY / Step mod only":
#ifdef SWARA_F07
        p==RANDOMIZE?"K4 Undo / Redo":p==PITCHPAGE?"STEPS K1 fine CV":p==ROUTING?"Note / Jam use C4":
#endif
        p==SAVE?(status==2?"Stop / Dry / wait":"SELECT Destination"):p==LOAD?"K1 Sound or Sequence":"HOME keeps edits";
    if(p==SAVE && kind==2)help=status==2?"Stop / Dry / wait":"Global settings only";
#ifdef SWARA_F08
    if(p==SAVE && status==2 && fx_busy)help="Panic / Dry / wait";
#endif
#ifdef SWARA_F09
    if(p==SAVE)help=reason?"HOME cancels":kind==2?"Global settings only":"SELECT Destination";
#endif
#ifdef SWARA_F12
    if(p==SAVE && kind<2 && !reason)help="PRESETS  Next empty";
#ifdef SWARA_F12_RC
    if(p==SAVE && kind<2)help="SELECT Slot / PRST Free";
    if(p==SAVE && kind<2 && group_needs_init(kind,destination[kind]))
        help=(unreadable_groups&(1u<<(destination[kind]/(kind?4:8))))?"SEL Retry read":"SYSTEM: Init Library";
    if(p==SAVE && save_pending)help="HOME cancels";
#else
    if(p==SAVE && kind<2 && (protected_slots&(1u<<(destination[kind]/(kind?8:16)))))help="Storage protected";
#endif
    if(p==SAVE && sequence_prompt && !reason)help=sequence_answer==2?"Store a pattern copy":
        sequence_answer==1?"Sound only":"K1  NO / YES";
#endif
    center(0,25,240,&FONT_S,help,C_WHITE);cv_blit(0,128);
    for(int i=0;i<4;i++){
        char idx[]="K1";idx[1]+=(char)i;
        cv_begin(60,64,TILE);cv_rect(0,0,2,64,INK);
        center(0,3,60,&FONT_S,labels[i],C_WHITE);center(0,24,60,&FONT_S,v[i],C_WHITE);
        center(0,44,60,&FONT_S,idx,AMBER);cv_blit(60*i,176);
    }
}
