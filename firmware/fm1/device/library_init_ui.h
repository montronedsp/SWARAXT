/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once

static void library_ui_close(void){
    if(library_ui_state==2)save_pause=0;
    library_ui_state=library_ui_yes=library_ui_next=0;
}
static void library_ui_edit(int select,const int *d){
    if(!library_ui_state){
        if(d[3]>0 && (library_conflicts() || setup_needs_init())){
            library_ui_state=1;
            library_ui_yes=0;
            status=0;
        }else if(select)page_to(TIMING);
    }else if(library_ui_state==1){
        if(d[0])library_ui_yes=d[0]>0;
        if(d[3]<0 || select)library_ui_close();
    }
}
static void library_ui_confirm(void){
    if(library_ui_state!=1 || !library_ui_yes)return;
    if(!library_conflicts() && !setup_needs_init()){library_ui_close();return;}
    if(storage_device()){status=storage_device()==SAVE_USB?16:4;return;}
    if(save_inputs()){status=2;return;}
    status=0;
    library_ui_next=library_conflicts()?0:GROUPS;
    library_ui_state=2;
}
static void library_ui_tick(void){
    if(library_ui_state!=2)return;
    // Return to the usual audio state as soon as the owner plays or receives
    // MIDI/clock. Completed groups remain committed and can be resumed later.
    if(save_inputs()){
        library_ui_close();status=2;return;
    }
    if(storage_device()){
        library_ui_close();status=storage_device()==SAVE_USB?16:4;return;
    }
    if(!save_pause){
        if(storage_reason() || !tail_settled())return;
        pause_for_save();
        return;
    }
    if(!save_idle())return;
    // A library repair must not create GLOBAL records or touch healthy pairs.
    unsigned result=1;
    if(library_ui_next==GROUPS){
        if(setup_needs_init())result=initialize_setup();
    }else if(library_conflicts()&(1u<<library_ui_next)){
        result=initialize_group(library_ui_next);
    }
    if(result==2)return;
    if(result!=1){library_ui_close();status=result;return;}
    if(++library_ui_next>GROUPS){
        library_ui_close();
        // Keep the SAVE retry hint visible for independently unreadable pairs.
        status=unreadable_groups?0:13;
    }
}
static void library_ui_title(void){
    if(library_ui_state==2){
        char progress[24]="Groups done: ";
        number(progress+13,library_ui_next);
        int global=library_ui_next==GROUPS && setup_needs_init();
        center(0,6,240,&FONT_S,!save_pause?"WAITING FOR IDLE":
               global?"Initializing GLOBAL":"Initializing library",AMBER);
        center(0,32,240,&FONT_S,global?"Keep power on":progress,C_WHITE);
    }else if(library_ui_state==1){
        center(0,6,240,&FONT_S,library_conflicts()?"Initialize User Library":"Initialize GLOBAL",AMBER);
        center(0,32,240,&FONT_S,library_ui_yes?"I have a backup: YES":"I have a backup: NO",C_WHITE);
    }else{
#ifdef SWARA_SCHED_TRACE
        center(0,6,240,&FONT_S,"Diagnostics build",AMBER);
#endif
        center(0,32,240,&FONT_S,"MontroneDSP " APP_VER,C_WHITE);
    }
}
static void library_ui_bottom(void){
    const char *row1="SELECT  Timing",*row2="SEL  Panic";
    if(library_ui_state==2){
        row1="HOME to stop";row2="Preserving valid sounds";
    }else if(library_ui_state==1){
        row1="K1 NO / YES   SEL OK";
        row2=library_conflicts() && setup_needs_init()?"Library + GLOBAL":"HOME cancels";
    }else if(library_conflicts() || setup_needs_init() || !prefs_log.readable || unreadable_groups){
        row1=library_conflicts()?"K4 Initialize Library":setup_needs_init()?"K4 Initialize GLOBAL":
            !prefs_log.readable?"Restart / check flash":"SEL Retry read in SAVE";
        row2="SELECT Timing / SEL Panic";
    }
    center(0,10,240,&FONT_S,row1,AMBER);
    center(0,35,240,&FONT_S,row2,C_WHITE);
}
