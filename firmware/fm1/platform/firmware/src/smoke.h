/* SPDX-License-Identifier: GPL-3.0-only
 * SWARA FM PLATFORM TEST, F01-C. Copyright 2026 MontroneDSP.
 * Main loop adapted from zvenson's Dinghy v0.6.1. The test sine is Dinghy's.
 * RC2 defers GLOBAL preferences to the idle foreground loop.
 */
#include "navigation.h"
#ifndef SCHED_STAGE
#define SCHED_STAGE(x) ((void)0)
#endif
#define AMBER RGB(255,199,73)
#define INK RGB(16,16,10)
#define TILE RGB(41,52,32)
#define KEY0 53u

typedef struct { uint8_t schema,octave,ch,internal,tempo,click; } Setup;
static Setup cfg = {1,2,0,0,120,0}; /* octave stored with a +2 bias */
static Nav nav;
static const uint8_t page_buttons[]={
    BTN_HOME,BTN_EDIT,BTN_ENV,BTN_LFO,BTN_ARP,BTN_SEQ,BTN_GLO,
#ifdef SWARA_F12_RC
    BTN_FX,BTN_SAVE,
#endif
};
static uint32_t idle_ok, dirty, chosen, cursor, status, last_change;
static uint8_t held[27];
#ifdef SWARA_F02
static const char *const profile[]={"Dual / Silent click","Dual / Beat click"};
#define IDLE_LABEL "Dual voice"
#define PLAN_LABEL "Planned page"
#elif defined(SWARA_F01_D)
static const char *const profile[]={"Saw / Silent click","Saw / Beat click"};
#define IDLE_LABEL "SWARA saw"
#define PLAN_LABEL "Planned page"
#else
static const char *const profile[]={"Sine / Silent click","Sine / Beat click"};
#define IDLE_LABEL "Test sine"
#define PLAN_LABEL "Sine only / planned page"
#endif
static const char *const pages[]={"HOME",
#ifdef SWARA_F12
    "MIXER","OSC 1","OSC 2","FILTER","DETAIL","MATRIX","FILTER","AMP ENV",
#else
    "OSC 1","OSC 2","MIX","FILTER","VOICE","MATRIX","ENV 1","ENV 2",
#endif
    "LFO 1","LFO 2","TIMING","ARP",
#if defined(SWARA_F07) && defined(SWARA_F12_RC)
    "RANDOM",
#endif
    "STEPS","CLOCK","PLAY MODE",
#ifdef SWARA_F07
#ifndef SWARA_F12_RC
    "RANDOM",
#endif
    "PITCH","ROUTING",
#endif
    "GLOBAL",
#ifdef SWARA_F12
    "MIDI","CLOCK","SYSTEM",
#else
    "PANIC",
#endif
    "BROWSE","SAVE","DISCARD","FX"};
static const char *const messages[]={"","Saved / verified","Busy - try later",
#ifdef SWARA_F12_RC
    "STORAGE PROTECTED",
#else
    "Storage protected",
#endif
    "Save failed","Loaded in RAM","Clock locked","Released","Channel held"
#ifdef SWARA_F03
    ,"Release first"
#ifdef SWARA_F05
    , "Empty slot","Stop and release","No free slot"
#ifdef SWARA_F12_RC
    ,"Repair complete","Log full / SAVE Setup","Restart / check flash","STOP USB AUDIO"
#endif
#endif
#endif
};
static char *number(char *p,uint32_t v){
    if(v>=100)*p++=(char)('0'+v/100);
    if(v>=10)*p++=(char)('0'+v/10%10);
    *p++=(char)('0'+v%10);*p=0;return p;
}
#ifdef SWARA_SCHED_SERVICE
// Only the application draw path, never recovery or the IRQ. Unlike
// app_idle this neither drains a message nor publishes a partial edit.
static inline void display_yield(void){
    if(idle_ok && cloud_posted!=cloud_done)cloud_service();
}
#endif
#ifdef SWARA_SCHED_EARLY
// Single foreground only. Service a finished ISR's job on either side
// of the coherent score / controls publication, never half way through.
static __attribute__((noinline)) void yield_wet(void){
    if(cloud_posted!=cloud_done)cloud_service();
}
#else
#define yield_wet() ((void)0)
#endif
static void app_idle(void){
    if(!idle_ok)return;
#ifdef SWARA_SCHED_TRACE
    unsigned prior=trace_stage;
    SCHED_STAGE(ST_IDLE);
#endif
#ifdef SWARA_F09
    cloud_service();
#endif
    SCHED_STAGE(ST_MIDI);
    midi_poll(1);
#ifdef SWARA_F07
    seq_output();
#endif
#ifdef SWARA_F01_D
    yield_wet();
    SCHED_STAGE(ST_SNAPSHOT);
    publish();
    yield_wet();
#endif
#ifdef SWARA_SCHED_TRACE
    SCHED_STAGE(prior);
#endif
}
static void apply(void){
    midi_ch=cfg.ch;clk_tempo=cfg.tempo;click_on=cfg.click;
    clock_set_sync(cfg.internal);
}
static int valid(const Setup *s){
    return s->schema==1 && s->octave<=4 && s->ch<=16 && s->internal<=1 &&
           s->tempo>=40 && s->tempo<=240 && s->click<=1;
}
#ifdef SWARA_F12_RC
static uint8_t preferred_tempo=120;
static int save_idle(void);
static uint32_t store_setup(void);
#else
static int safe_sector(void){
    Setup s;
    if(!settings_load(&s,sizeof s))return valid(&s);
#ifdef DINGHY_HOST
    return !host_set[0];
#else
    /* Unknown, corrupt or foreign records are read-only, even if the header is blank. */
    uint8_t buf[64];uint32_t off,i;
    for(off=0;off<4096u;off+=sizeof buf){
        if(st_read(SETTINGS_AT+off,buf,sizeof buf))return 0;
        for(i=0;i<sizeof buf;i++)if(buf[i]!=255u)return 0;
    }
    return 1;
#endif
}
#ifdef SWARA_F09
static int save_idle(void);
#endif
static uint32_t store_setup(void){
    Setup check;
    if(!quiet() || any_midi() || clk_run || clk_req || clk_ext() || click_left || fm1_in.notes || fm1_ms-last_change<500u)return 2;
    if(!safe_sector())return 3;
    if(!quiet() || clk_run || clk_ext() || fm1_in.notes)return 2;
#ifdef SWARA_F09
    if(!save_idle())return 2;
#endif
    if(settings_save(&cfg,sizeof cfg) || settings_load(&check,sizeof check) ||
       check.schema!=cfg.schema || check.octave!=cfg.octave || check.ch!=cfg.ch ||
       check.internal!=cfg.internal || check.tempo!=cfg.tempo || check.click!=cfg.click)return 4;
    dirty=0;return 1;
}
#endif
static int limit(int x,int a,int b){return x<a?a:x>b?b:x;}
#ifdef SWARA_F05
static void song_confirm(void);
#endif
#ifdef SWARA_SCHED_TRACE
static unsigned trace_page;
#endif
#ifdef SWARA_F12
#include "envelope_knobs.h"
#endif
#ifdef SWARA_F12_RC
static unsigned library_ui_state,library_ui_yes,library_ui_next;
static unsigned save_pending;
static void cancel_save(void){save_pending=0;save_pause=0;}
static void library_ui_close(void);
static void library_ui_edit(int select,const int *d);
static void library_ui_confirm(void);
static void library_ui_title(void);
#endif
static void page_to(int p){
#ifdef SWARA_F12_RC
    if(p!=PANIC)library_ui_close();
    if(p!=SAVE)cancel_save();
#endif
#if defined(SWARA_F12) && !defined(SWARA_F12_LIVE)
    if(p!=nav.page)memset(envelope_turns,0,sizeof envelope_turns);
#endif
#ifdef SWARA_F05
    if(p!=nav.page){step_keys=record_mode=0;++panel_revision;}
#endif
#ifdef SWARA_F09
    if(p!=SAVE)save_pause=0;
#endif
#ifdef SWARA_SCHED_TRACE
    if(p!=TIMING)trace_page=0;
#endif
    nav.page=p;status=0;
}
#ifdef SWARA_SCHED_TRACE
static void trace_turn(void);
#endif
static void confirmed(void){
#ifdef SWARA_F12_RC
    if(nav.page==PANIC && library_ui_state){library_ui_confirm();return;}
#endif
#ifdef SWARA_F12
    if(nav.page==MIX || nav.page==VOICE){
        int next=nav.page==MIX?VOICE:MIX;
        nav.last[B_EDIT]=next-first[B_EDIT];page_to(next);return;
    }
#endif
#ifdef SWARA_SCHED_TRACE
    if(nav.page==TIMING){trace_turn();++panel_revision;return;}
#endif
#ifdef SWARA_F05
    if(nav.page!=PANIC){song_confirm();return;}
    {
#else
    if(nav.page==LOAD && dirty)page_to(DISCARD);
    else if(nav.page==LOAD || nav.page==DISCARD){
        chosen=cursor;cfg.click=(uint8_t)chosen;click_on=chosen;
        dirty=1;last_change=fm1_ms;page_to(HOME);status=5;
    }else if(nav.page==SAVE){
        uint32_t result=store_setup();page_to(HOME);status=result;
    }else if(nav.page==PANIC){
#endif
        uint32_t i;
        for(i=0;i<27;i++)if(held[i]){panel_note[held[i]]=0;key_note(0,held[i],0);held[i]=0;}
        clear_all();clock_stop();page_to(HOME);status=7;
    }
}
static void center(int,int,int,const felucca_font_t*,const char*,uint16_t);
#ifdef SWARA_F12_RC
static const char *const page_titles[PAGES]={
    [HOME]="Home",[MIX]="Mixer",[OSC1]="Oscillator 1",[OSC2]="Oscillator 2",
    [FILTER]="Filter",[VOICE]="Mixer Detail",[MATRIX]="Mod Matrix",
    [ENV1]="Filter Env",[ENV2]="Amp Env",[LFO1]="LFO 1",[LFO2]="LFO 2",
    [TIMING]="Timing",[ARP]="Arpeggiator",[STEPS]="Steps",[CLOCK]="Seq Clock",
    [PLAYMODE]="Play Mode",[RANDOMIZE]="Randomize",[PITCHPAGE]="Seq Pitch",
    [ROUTING]="Seq Routing",[GLOBAL]="Performance",[G_MIDI]="MIDI",
    [G_CLOCK]="Global Clock",[PANIC]="System",[LOAD]="Browse",[SAVE]="Save",
    [DISCARD]="Confirm",[FX]="Board FX"
};
static void page_heading(const char *title){
    const felucca_font_t *font=text_w(&FONT_L,title)<=224?&FONT_L:&FONT_S;
    cv_begin(240,40,INK);
    center(0,font==&FONT_L?4:12,240,font,title,C_WHITE);
    cv_blit(0,30);
}
static void page_section(int page){
    static const char *const groups[]={"HOME","EDIT","ENV","LFO","ARP","SEQ","GLO"};
    int group=family(page);
    if(!group){
        cv_text(6,7,&FONT_S,page==FX?"FX":page==HOME?"HOME":"LIBRARY",INK);
        return;
    }
    const char *name=groups[group];
    cv_text(6,7,&FONT_S,name,INK);
    if(count[group]>1){
        char index[]="1/1";
        index[0]+=(char)(page-first[group]);
        index[2]+=(char)(count[group]-1);
        cv_text(10+text_w(&FONT_S,name),7,&FONT_S,index,INK);
    }
}
#endif
#ifdef SWARA_F01_D
#include "voice_panel.h"
#ifdef SWARA_F03
#include "classic_panel.h"
#ifdef SWARA_F04
#include "mod_panel.h"
#ifdef SWARA_F08
#include "fx_panel.h"
#ifdef SWARA_F09
#include "clouds_panel.h"
#endif
#endif
#endif
#endif
#endif
#ifdef SWARA_F05
#ifdef SWARA_F12
#include "global_panel.h"
#endif
#include "song_panel.h"
#ifdef SWARA_F12_RC
#include "library_init_ui.h"
#endif
#ifdef SWARA_F06
#include "splash.h"
#endif
#endif
static void controls(uint32_t b){
#ifdef SWARA_F06
#ifdef SWARA_F12_STARTUP
    if(b){
        splash_moved=1;
        if(splash_active)startup_cancel();
    }
#else
    if(b)splash_moved=1;
#endif
#endif
    int e,delta[4],i;
#ifdef SWARA_F12_RC
    Preferences prior_preferences=preferences();
    if(b)setup_activity=fm1_ms;
#endif
    int old_oct=cfg.octave, old_ch=cfg.ch, old_clk=cfg.internal, old_t=cfg.tempo, old_click=cfg.click;
    for(i=B_HOME;i<=B_GLO;i++)if(b&(1u<<page_buttons[i])){page_to(navigate(&nav,i));break;}
#ifdef SWARA_F05
    if(b&(1u<<BTN_PLAY)){
        if(clk_run){record_mode=0;++panel_revision;}
        clock_toggle();
    }
    if(b&(1u<<BTN_REC))recorder();
#else
    if(b&(1u<<BTN_PLAY))clock_toggle();
    if(b&(1u<<BTN_REC))page_to(STEPS); /* no recorder */
#endif
    if(b&(1u<<BTN_FX)){
#ifdef SWARA_F09
        space_page=0;
#endif
        page_to(FX);
    }
    if(b&(1u<<BTN_OCT_DOWN) && cfg.octave)cfg.octave--;
    if(b&(1u<<BTN_OCT_UP) && cfg.octave<4)cfg.octave++;
    if(b&(1u<<BTN_HOME)){
#ifdef SWARA_F12_RC
        if(cfg.octave!=old_oct)setup_changed();
#endif
        return;
    }
#ifdef SWARA_F05
#ifdef SWARA_F12_RC
    if(b&(1u<<BTN_SAVE)){if(nav.page!=SAVE)begin_save();}
#else
    if(b&(1u<<BTN_SAVE)){if(nav.page==SAVE)confirmed();else begin_save();}
#endif
#else
    if(b&(1u<<BTN_SAVE)){if(nav.page==SAVE)confirmed();else page_to(SAVE);}
#endif
    else if(b&(1u<<BTN_SEL))confirmed();
    e=fm1_enc_take(ENC_ALGORITHM);
#ifdef SWARA_F12_RC
    if(e)setup_activity=fm1_ms;
#endif
#ifdef SWARA_F06
#ifdef SWARA_F12_STARTUP
    if(e){
        splash_moved=1;
        if(splash_active)startup_cancel();
    }
#else
    if(e)splash_moved=1;
#endif
#endif
    if(e){int d=e<0?-1:1;page_to(turn_page(&nav,d));e-=d;
        if(family(nav.page))e%=count[family(nav.page)];else e=0;
        while(e){page_to(turn_page(&nav,d));e-=d;}}
    e=fm1_enc_take(ENC_PRESETS);
#ifdef SWARA_F12_RC
    if(e)setup_activity=fm1_ms;
#endif
#ifdef SWARA_F06
#ifdef SWARA_F12_STARTUP
    if(e){
        splash_moved=1;
        if(splash_active)startup_cancel();
    }
#else
    if(e)splash_moved=1;
#endif
#endif
#ifdef SWARA_F05
#ifdef SWARA_F12
    if(e && nav.page==SAVE){
#ifdef SWARA_F12_RC
        cancel_save();
#endif
        seek_empty(e);
    }
#endif
    if(e && nav.page!=SAVE && nav.page!=DISCARD)browse_move(e);
#else
    if(e && nav.page!=SAVE && nav.page!=DISCARD){page_to(LOAD);cursor^=(uint32_t)e&1u;}
#endif
    e=fm1_enc_take(ENC_SELECT);
#ifdef SWARA_F06
#ifdef SWARA_F12_STARTUP
    if(e){
        splash_moved=1;
        if(splash_active)startup_cancel();
    }
#else
    if(e)splash_moved=1;
#endif
#endif
    if(e && nav.page==HOME){
        if(clk_ext())status=6;
        else {
            cfg.tempo=(uint8_t)limit((int)cfg.tempo+e,40,240);
#ifdef SWARA_F12_RC
            preferred_tempo=cfg.tempo;
#endif
        }
    }
#ifndef SWARA_F05
    else if(e && nav.page==LOAD) cursor^=(uint32_t)e&1u;
#endif
    for(i=0;i<4;i++)delta[i]=fm1_enc_take(ENC_KNOB1+(uint32_t)i);
#ifdef SWARA_F12_RC
    if(e || delta[0] || delta[1] || delta[2] || delta[3])setup_activity=fm1_ms;
#endif
#ifdef SWARA_F12
    if(nav.page==ENV1 || nav.page==ENV2){
#ifdef SWARA_F12_LIVE
        envelope_controls(e,delta);
        e=0; // Speed belongs to GLOBAL, not to the envelope parameters.
#else
        uint32_t now=fm1_ms;
        for(i=0;i<4;i++)delta[i]=envelope_delta(i,delta[i],now);
#endif
    }
#endif
#ifdef SWARA_F01_D
#ifdef SWARA_F02
#ifdef SWARA_F03
#ifdef SWARA_F05
    Sound before,after;
#ifdef SWARA_F06
#ifdef SWARA_F12_STARTUP
    if(delta[0] || delta[1] || delta[2] || delta[3]){
        splash_moved=1;
        if(splash_active)startup_cancel();
    }
#else
    if(delta[0] || delta[1] || delta[2] || delta[3])splash_moved=1;
#endif
    Tone before_tone=pair.motion.tone;
#ifdef SWARA_F08
    FxPatch before_fx=pair.motion.fx;
#ifdef SWARA_F09
#ifdef SWARA_F12_RC
    CloudPatch before_space=space;
#endif
    if(nav.page==FX && e)space_page=e>0;
    if(nav.page==FX && space_page)space_edit(delta);
    else
#endif
    if(nav.page==FX)fx_edit(delta);
#endif
#endif
    int editing=!song_page(nav.page) && (e || delta[0] || delta[1] || delta[2] || delta[3]);
    if(editing)capture(&before,&mono.patch,&pair,&filter_patch,patch_name);
    if(song_page(nav.page))song_edit(nav.page,e,delta);
#endif
    board_edit(nav.page,e,delta);
#ifdef SWARA_F04
    edit_motion(nav.page,e,delta);
#endif
#endif
    dual_edit(nav.page,e,delta);
#endif
    voice_edit(delta);
#ifdef SWARA_F05
    if(editing){
        capture(&after,&mono.patch,&pair,&filter_patch,patch_name);
        if(!same_bytes(&before,&after,sizeof before)
#ifdef SWARA_F06
#ifdef SWARA_F08
            || !same_bytes(&before_fx,&pair.motion.fx,sizeof before_fx)
#ifdef SWARA_F12_RC
            || !same_bytes(&before_space,&space,sizeof before_space)
#endif
#endif
            || !same_bytes(&before_tone,&pair.motion.tone,sizeof before_tone)
#endif
        ){sound_dirty=1;last_change=fm1_ms;status=0;}
    }
#endif
    if(nav.page==HOME)delta[3]=0;
#endif
#ifdef SWARA_F12
    global_edit(nav.page,e,delta);
#else
    if(nav.page==GLOBAL || nav.page==HOME){
        if(delta[0]){
            if(!quiet() || fm1_in.notes || midi_sustain || any_midi())status=8;
            else cfg.ch=(uint8_t)limit((int)cfg.ch+delta[0],0,16);
        }
        if(delta[1])cfg.internal=delta[1]>0;
        if(delta[2]){
            if(clk_ext())status=6;else cfg.tempo=(uint8_t)limit((int)cfg.tempo+delta[2],40,240);
        }
        if(delta[3])cfg.click=delta[3]>0;
    }
#endif
    if(old_oct!=cfg.octave || old_ch!=cfg.ch || old_clk!=cfg.internal || old_t!=cfg.tempo || old_click!=cfg.click){
#ifndef SWARA_F12_RC
        dirty=1;last_change=fm1_ms;status=0;
#endif
        midi_ch=cfg.ch;clk_tempo=cfg.tempo;click_on=cfg.click;
        if(old_clk!=cfg.internal)clock_set_sync(cfg.internal);
    }
#ifdef SWARA_F12_RC
    Preferences edited=preferences();
    if(!same_bytes(&prior_preferences,&edited,sizeof edited))setup_changed();
#endif
}
static void center(int x,int y,int w,const felucca_font_t *font,const char *s,uint16_t c){
    cv_text(x+(w-text_w(font,s))/2,y,font,s,c);
}
static void screen(int force){
    static uint32_t oldtop=~0u, oldmid=~0u, oldbottom=~0u;
    uint32_t run=clk_run, ext=(uint32_t)clk_ext(), p=(uint32_t)nav.page;
#ifdef SWARA_F05
    static int from_song;
    static uint32_t old_revision;
    if(song_page(p)){
        song_screen(force || !from_song,p,run,ext);
        from_song=1;return;
    }
    if(from_song || old_revision!=panel_revision){
        from_song=0;old_revision=panel_revision;force=1;
    }
#endif
    uint32_t top=p | run<<6 | ext<<7 | dirty<<8 | (uint32_t)cfg.tempo<<9;
#ifdef SWARA_F05
    top|=(uint32_t)sound_dirty<<17|(uint32_t)pattern_dirty<<18|(uint32_t)arp_enabled<<19;
#endif
    uint32_t mid=p | status<<6 | cursor<<10 | (uint32_t)cfg.octave<<11 | last_note<<14 | midi_src<<23;
#ifdef SWARA_F12_LIVE
    if(p==ENV1 || p==ENV2)mid|=(uint32_t)envelope_speed<<26;
#endif
    uint32_t bottom=p | (uint32_t)cfg.ch<<5 | (uint32_t)cfg.internal<<10 | (uint32_t)cfg.tempo<<11 |
                    (uint32_t)cfg.click<<19 | ext<<20;
#ifdef SWARA_F12_RC
    top|=(unsigned)setup_failed<<20 | (unsigned)(filter_trip!=0)<<21;
    if(family(p)==B_GLO)mid|=dirty<<28 | (unsigned)setup_failed<<29;
    if(p==PANIC){
        mid=p | status<<6 | library_ui_state<<12 | library_ui_yes<<14 | library_ui_next<<16 | (unsigned)save_pause<<23;
        bottom=mid | (unsigned)(library_conflicts()!=0)<<27 | (unsigned)setup_needs_init()<<28 |
               (unsigned)(unreadable_groups!=0)<<29 | (unsigned)!prefs_log.readable<<30;
    }
#endif
    char bpm[10],ch[5],oct[8]="OCT +0",note[9]="Ready";
    static const char *const keys[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    number(bpm,cfg.tempo);number(ch,cfg.ch);
#ifdef SWARA_F01_D
    bottom=sound_strip_key(p,bottom);
#ifdef SWARA_F12
    if(family(p)==B_GLO){
        bottom|=(unsigned)fx_lock<<21|(unsigned)seq_lock<<22|(unsigned)pc_enabled<<23|
                (unsigned)pc_factory<<24|(unsigned)send_sequence<<25|(unsigned)filter_patch.on<<26;
        if(bottom!=oldbottom)oldmid=~0u;
    }
#endif
#endif
#ifdef SWARA_F02
    /* Compare all displayed patch fields. Keep transport and gating out of
       this key so held notes never cause redundant LCD transfers. */
    static DualPatch shown;
    static uint8_t shown_timbre;
    static int8_t shown_range;
    if(dual_page(p) && (shown_timbre!=mono.patch.timbre || shown_range!=mono.patch.range ||
       shown.shape[0]!=pair.shape[0] || shown.shape[1]!=pair.shape[1] ||
       shown.second!=pair.second || shown.range2!=pair.range2 || shown.detune!=pair.detune ||
       shown.op!=pair.op || shown.balance!=pair.balance || shown.sub!=pair.sub ||
       shown.noise!=pair.noise || shown.subshape!=pair.subshape ||
#ifdef SWARA_F06
       shown.motion.tone.track!=pair.motion.tone.track ||
#endif
       shown.mask!=pair.mask || shown.trim!=pair.trim)){
        shown=pair;shown_timbre=mono.patch.timbre;shown_range=mono.patch.range;
        oldbottom=~0u;oldmid=~0u;
    }
#endif
#ifdef SWARA_F03
    static uint32_t previous_filter;
    uint32_t board_key=filter_patch.cut|((uint32_t)filter_patch.res<<8)|
        ((uint32_t)filter_patch.on<<16)|(filter_trip<<17)|((first_note!=0u)?1u<<26:0u);
    if(previous_filter!=board_key){
        if((previous_filter^board_key)>>16)force=1;
        previous_filter=board_key;oldmid=~0u;oldbottom=~0u;
    }
#endif
#ifdef SWARA_F04
#ifdef SWARA_F08
    unsigned fx_state=loop_status;
#ifdef SWARA_F09
    static uint32_t prev_wet,prev_trip,prev_span;
    if(prev_trip!=cloud_trip){force=1;prev_trip=cloud_trip;}
    if(p==TIMING && (prev_wet!=cloud_peak || prev_span!=cloud_span)){
        oldmid=~0u;prev_wet=cloud_peak;prev_span=cloud_span;
    }
    if(p==FX && space_page){
        bottom=p | (unsigned)space.mix<<5 | (unsigned)space.decay<<12 |
               (unsigned)space.damp<<19 | (unsigned)space.on<<26 | (1u<<29);
        mid=bottom;
    }else
#endif
    if(p==FX){
        const FxPatch f=pair.motion.fx;
        bottom=p | (unsigned)f.program<<5 | (unsigned)f.x<<10 | (unsigned)f.y<<17 | (unsigned)f.on<<23;
#if defined(SWARA_F09) && !defined(SWARA_F12_LIVE)
        bottom|=(unsigned)fine_select<<28;
#elif defined(SWARA_F12_MODES)
        if(delay_program(f.program))bottom|=(unsigned)delay_legacy<<28;
#endif
        mid=bottom | (fx_state<<24);
    }
#endif
    static uint32_t last_edit,last_peak,last_missed;
    if(last_edit!=motion_edit){
        last_edit=motion_edit;oldmid=oldbottom=~0u;
    }
    if(p==TIMING && (last_peak!=peak_ticks || last_missed!=missed)){
        last_peak=peak_ticks;last_missed=missed;oldmid=~0u;
    }
#endif
    if(force || bottom!=oldbottom){
        uint32_t i;
        oldbottom=bottom;
#ifdef SWARA_F01_D
#ifdef SWARA_F04
        if(p==HOME || (p>=GLOBAL && p<PANIC) || dual_page(p) || p==FILTER || motion_page(p)
#ifdef SWARA_F08
           || p==FX
#endif
           ){
#else
        if(p==TIMING)timing_strip();
#ifdef SWARA_F02
        else if(p==HOME || p==GLOBAL || dual_page(p) || p==ENV2
#ifdef SWARA_F03
                || p==FILTER
#endif
                ){
#else
        else if(p==HOME || p==GLOBAL || p==OSC1 || p==ENV2){
#endif
#endif
#else
        if(p==HOME || p==GLOBAL){
#endif
            const char *labels[]={"CHAN","SYNC","BPM","CLICK"};
            const char *v[]={cfg.ch?ch:"Omni",cfg.internal?"Int":"Auto",ext?"Ext":bpm,cfg.click?"On":"Off"};
#ifdef SWARA_F01_D
            char buf[4][6];
#ifdef SWARA_F02
            if(dual_page(p))dual_strip(p,labels,v,buf);
            else
#endif
                sound_strip(p,labels,v,buf);
#ifdef SWARA_F03
            if(board_page(p))board_strip(p,labels,v,buf);
#ifdef SWARA_F04
            motion_strip(p,labels,v,buf);
#ifdef SWARA_F12
            global_strip(p,labels,v);
#endif
#ifdef SWARA_F08
#ifdef SWARA_F09
            if(p==FX && space_page)space_strip(labels,v,buf);
            else
#endif
            if(p==FX)fx_strip(labels,v,buf);
#endif
#endif
#endif
#endif
            for(i=0;i<4;i++){
                char idx[]="K1";idx[1]+=(char)i;
                cv_begin(60,64,TILE);cv_rect(0,0,2,64,INK);
                center(0,3,60,&FONT_S,labels[i],C_WHITE);center(0,24,60,&FONT_S,v[i],C_WHITE);
                center(0,44,60,&FONT_S,idx,AMBER);cv_blit(i*60,176);
            }
        }else{
            cv_begin(240,64,TILE);
#ifdef SWARA_F12_RC
            if(p==PANIC)library_ui_bottom();
            else{
#endif
            center(0,10,240,&FONT_S,p==LOAD?"SEL  Load click setup":p==DISCARD?"SEL  Replace click":p==SAVE?"SEL / SAVE  Confirm":
                p==PANIC?"SEL  All notes off":PLAN_LABEL,AMBER);
            center(0,35,240,&FONT_S,"HOME  Return",C_WHITE);
#ifdef SWARA_F12_RC
            }
#endif
            cv_blit(0,176);
        }
    }
    if(force || top!=oldtop){
        oldtop=top;cv_begin(240,30,AMBER);
#ifdef SWARA_F09
        if(cloud_trip)cv_text(6,7,&FONT_S,cloud_trip==WET_LATE?"WET LAG":
                             cloud_trip==WET_WORK?"WET CPU":"WET ISR",INK);
        else
#endif
#ifdef SWARA_F12_RC
        if(filter_trip)cv_text(6,7,&FONT_S,"LOAD LIMIT",INK);
        else page_section(p);
#else
        cv_text(6,7,&FONT_S,pages[p],INK);
#endif
#ifdef SWARA_F05
#ifdef SWARA_F12_RC
        if(dirty && !filter_trip)cv_text(75,7,&FONT_S,setup_failed || !safe_sector()?"!":"G",INK);
        if(sound_dirty || pattern_dirty)cv_text(86,7,&FONT_S,"*",INK);
#else
        if(dirty || sound_dirty || pattern_dirty)cv_text(86,7,&FONT_S,"*",INK);
#endif
        if(arp_enabled)cv_text(99,7,&FONT_S,"A",INK);
#else
        if(dirty)cv_text(86,7,&FONT_S,"*",INK);
#endif
        center(98,7,78,&FONT_S,ext?"EXT":bpm,INK);
        center(174,7,66,&FONT_S,run?"PLAY":"STOP",INK);cv_blit(0,0);
    }
    if(force || mid!=oldmid){
        oldmid=mid;
        if(last_note<=127){
            const char *t=keys[last_note%12];char *q=note;
            while(*t)*q++=*t++;
            if(last_note<12){*q++='-';*q++='1';*q=0;}else number(q,last_note/12-1);
        }
        if(cfg.octave<2)oct[4]='-';
        oct[5]=(char)('0'+(cfg.octave<2?2-cfg.octave:cfg.octave-2));
#ifdef SWARA_F12_RC
        static unsigned old_heading=~0u;
        unsigned heading=p==FX && space_page?PAGES:p;
        if(force || heading!=old_heading){
            old_heading=heading;
            if(p!=HOME)page_heading(heading==PAGES?"Clouds":page_titles[p]);
            else{
#else
        if(force){
#endif
            const char *name=APP_NAME;
#ifdef SWARA_F03
#ifdef SWARA_F12_RC
            name=page_titles[HOME];
#else
            name=filter_trip?"LOAD LIMIT / FILTER":filter_patch.on?APP_NAME:"SWARA FM  /  DRY";
#endif
#endif
#ifdef SWARA_F05
#ifdef SWARA_F12
            if(!filter_trip && (p==ENV1 || p==ENV2))name=p==ENV1?"FILTER ENV":"AMP ENV";
#endif
            char title[25]="SWARA  DRY  ";
            if(p==HOME
#ifndef SWARA_F12_RC
               && !filter_trip
#endif
               ){
                if(filter_patch.on)memcpy(title+7,"CLS",3);
                memcpy(title+12,patch_name.text,sizeof patch_name.text);
#ifdef SWARA_F06
                if(loaded_program){
                    memcpy(title,filter_patch.on?"CLS 00  ":"DRY 00  ",8);
                    unsigned display_id=loaded_program;
#ifdef SWARA_F07
                    display_id=xt_number(loaded_program);
#endif
                    title[4]+=display_id/10;title[5]+=display_id%10;
                    const char *label=programs[loaded_program-1].title;
                    int j=0;
                    while(j<16 && label[j]){title[8+j]=label[j];++j;}
                    title[8+j]=0;
                }
#endif
                name=title;
            }
#endif
            cv_begin(240,40,INK);center(0,12,240,&FONT_S,name,C_WHITE);cv_blit(0,30);
#ifdef SWARA_F12_RC
            }
#endif
        }
        cv_begin(240,58,INK);
#ifdef SWARA_F12
        if(family(p)==B_GLO)global_title(p);
        else
#endif
        if(p==HOME || p==GLOBAL)center(0,10,240,&FONT_L,note,AMBER);
#ifdef SWARA_F01_D
#ifdef SWARA_F02
#ifdef SWARA_F03
        else if(p==FILTER)board_title();
#ifdef SWARA_F04
        else if(motion_page(p))motion_title(p);
#ifdef SWARA_F08
#ifdef SWARA_F09
        else if(p==FX && space_page)space_title();
#endif
        else if(p==FX)fx_title(fx_state);
#endif
#endif
#endif
        else if(dual_page(p))dual_title(p);
#endif
        else if(p==OSC1 || p==ENV2 || p==TIMING)
            center(0,18,240,&FONT_S,p==OSC1?"SWARA saw":p==ENV2?"Amplitude / RAM":"Audio load",AMBER);
#endif
        else center(0,18,240,&FONT_S,p==SAVE?"Save settings?":p==PANIC?"Panic?":p==DISCARD?"Replace click setting?":p==LOAD?profile[cursor]:pages[p],AMBER);
        cv_blit(0,70);
        cv_begin(240,48,INK);
#ifdef SWARA_F02
#ifdef SWARA_F03
#ifdef SWARA_F04
#ifdef SWARA_F08
#ifdef SWARA_F09
        if(p==FX && space_page)space_help();
        else
#endif
        if(p==FX)fx_help();
        else
#endif
        if(motion_page(p))motion_help(p);
        else
#endif
        if(p==FILTER)board_help();
        else
#endif
        if(dual_page(p))dual_help(p);
        else
#endif
#ifdef SWARA_F12
#ifdef SWARA_F12_RC
        if(!status && p==PANIC)center(0,12,240,&FONT_S,library_ui_state==1?"Backup before confirm":library_ui_state==2?"Do not power off":"128 Sounds / 64 Seq",C_WHITE);
        else
#endif
#ifdef SWARA_F12_RC
        if(!status && family(p)==B_GLO)center(0,12,240,&FONT_S,
            setup_failed==PREF_FULL?"Log full / SAVE Setup":setup_failed==PREF_IO?"Restart / check flash":
            setup_failed==3 && prefs_log.foreign[1]?"Spare protected":
            setup_needs_init()?"Initialize in SYSTEM":
            setup_failed?"Setup save failed":
            dirty?"GLOBAL save pending":"GLOBAL autosave",C_WHITE);
#else
        if(!status && family(p)==B_GLO)center(0,12,240,&FONT_S,p==PANIC?"SEL Panic / SAVE Setup":"ALG Page / SAVE Setup",C_WHITE);
#endif
        else
#endif
        if(status)center(0,12,240,&FONT_S,messages[status],status>=2 && status<=4?RGB(255,96,88):C_WHITE);
        else{
            cv_text(8,12,&FONT_S,oct,C_WHITE);
#ifdef SWARA_F05
#ifdef SWARA_F12
            if(p==HOME && last_note==255)center(74,12,160,&FONT_S,"< MIX    OSC >",C_WHITE);
#else
            if(p==HOME && last_note==255)center(74,12,160,&FONT_S,ext?"BPM locked":"SELECT BPM",C_WHITE);
#endif
            else
#endif
            center(74,12,160,&FONT_S,p==LOAD?"No auto-load":last_note==255?IDLE_LABEL:midi_src==1?"Last / USB":midi_src==2?"Last / TRS":"Last / keys",C_WHITE);
        }
        cv_blit(0,128);
    }
}
#ifdef SWARA_F12_RC
static void navigation_backlight(void){
    for(unsigned i=0;i<sizeof page_buttons;i++)fm1_led_key_glow(page_buttons[i],1);
}
static void navigation_lights(void){
    static unsigned previous=~0u;
    int page=nav.page, group=family(page);
    unsigned bright=group!=B_HOME || page==HOME?1u<<page_buttons[group]:0;
    if(arp_enabled)bright|=1u<<BTN_ARP;
    if(page==FX || ((pair.motion.fx.on || (space.on && !cloud_trip)) && !filter_trip))
        bright|=1u<<BTN_FX;
    if(page==SAVE)bright|=1u<<BTN_SAVE;
    unsigned changed=previous==~0u?~0u:bright^previous;
    if(changed){
        previous=bright;
        for(unsigned i=0;i<sizeof page_buttons;i++){
            unsigned bit=1u<<page_buttons[i];
            if(changed&bit)fm1_led_key(page_buttons[i],(bright&bit)!=0);
        }
    }
}
#endif
static void app_main(void){
    uint32_t prev=0,k,force=1;
#ifndef SWARA_F12_RC
    Setup s;
#endif
#ifdef SWARA_F05
    int was_recording=0;
#endif
#ifndef SWARA_F12_RC
    if(!settings_load(&s,sizeof s) && valid(&s))cfg=s;
    chosen=cursor=cfg.click;apply();
#endif
#ifdef SWARA_F05
#ifdef SWARA_F07
    instrument_boot();
#endif
#ifdef SWARA_F12_RC
    setup_boot();
#endif
    scan_library();publish();
#ifdef SWARA_F06
    splash_start=fm1_ms;
#ifdef SWARA_F12_STARTUP
    splash_sync_pending=1;
#endif
#endif
#endif
#ifdef SWARA_F12_RC
    navigation_backlight();
#endif
    for(;;){
        uint32_t keys,down,up,rel,b,lit=0,base;
        SCHED_STAGE(ST_LOOP);
#ifdef SWARA_F09
        // An IRQ can land between the last LCD wait and the next poll.
        // Give a pending block first access to the foreground.
        if(cloud_posted!=cloud_done)cloud_service();
#endif
        SCHED_STAGE(ST_PLATFORM);
        platform_poll();
        SCHED_STAGE(ST_CLOCK);
        clock_poll();
#ifdef SWARA_F09
        cloud_service();
#endif
#ifdef SWARA_F05
        if(record_mode==2 && (clk_req==2 || (!clk_run && playhead==255 && was_recording))){
            record_mode=0;++panel_revision;
        }
        was_recording=record_mode==2 && clk_run;
#endif
        SCHED_STAGE(ST_KEYS);
        keys=fm1_in.notes;down=keys&~prev;up=prev&~keys;prev=keys;
        base=KEY0+12u*cfg.octave-24u;
        for(k=0;k<27u;k++){
#ifdef SWARA_F05
            if((down>>k&1u) && select_white(k))continue;
#endif
            if(down>>k&1u){held[k]=(uint8_t)(base+k);midi_src=0;if(!panel_note[held[k]]++)key_note(1,held[k],100);}
            if((up>>k&1u) && held[k]){if(!--panel_note[held[k]])key_note(0,held[k],0);held[k]=0;}
        }
        SCHED_STAGE(ST_EDIT);
        b=fm1_input_edges(&rel);controls(b);
        SCHED_STAGE(ST_MIDI);
        midi_poll(0);
#ifdef SWARA_F07
        seq_output();
#endif
        base=KEY0+12u*cfg.octave-24u;
#ifdef SWARA_F01_D
        yield_wet();
        SCHED_STAGE(ST_SNAPSHOT);
        publish();
        yield_wet();
        SCHED_STAGE(ST_LED);
        for(k=0;k<mono.count;++k){
            uint32_t pitch=mono.order[k];
            if(pitch>=base && pitch<base+27u)lit|=1u<<(pitch-base);
        }
#else
        for(k=0;k<NV;k++)if(voice[k].gate && voice[k].note>=base && voice[k].note<base+27u)lit|=1u<<(voice[k].note-base);
#endif
        for(k=0;k<27u;k++)fm1_led_key(KEY_LED(k),lit>>k&1u);
        fm1_led_key(BTN_OCT_DOWN,cfg.octave<2);fm1_led_key(BTN_OCT_UP,cfg.octave>2);
        fm1_led_key(BTN_PLAY,clk_run);
#ifdef SWARA_F12_RC
        fm1_led_key(BTN_REC,record_mode!=0);
        navigation_lights();
#else
        fm1_led_key(BTN_GLO,family(nav.page)==B_GLO);
#ifdef SWARA_F05
#ifdef SWARA_F08
#ifdef SWARA_F09
        fm1_led_key(BTN_FX,(pair.motion.fx.on || (space.on && !cloud_trip)) && !filter_trip);
#else
        fm1_led_key(BTN_FX,pair.motion.fx.on && !filter_trip);
#endif
#endif
        fm1_led_key(BTN_REC,record_mode!=0);fm1_led_key(BTN_ARP,arp_enabled);
        fm1_led_key(BTN_SEQ,pattern_page(nav.page) && nav.page!=ARP);
#endif
#endif
#ifdef SWARA_F09
        // Also cover IRQs during controls and MIDI, before drawing.
        if(cloud_posted!=cloud_done)cloud_service();
#endif
#ifdef SWARA_F12_RC
        save_tick();
        library_ui_tick();
        if(!splash_active)setup_tick();
#endif
        SCHED_STAGE(ST_DRAW);
        idle_ok=1;
#ifdef SWARA_F06
        int opening=splash_active;
        if(!splash_draw(force))screen(force || opening);
#else
        screen(force);
#endif
        idle_ok=0;force=0;
    }
}
