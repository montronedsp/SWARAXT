/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once

static void library_ui_close(void){
    if(library_ui_state==2)save_pause=0;
    library_ui_state=library_ui_yes=library_ui_next=0;
}
static void library_ui_edit(int select,const int *d){
    if(!library_ui_state){
        if(d[3]>0){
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
    if(storage_device()){status=storage_device()==SAVE_USB?16:4;return;}
    if(save_inputs()){status=2;return;}
    status=0;
    library_ui_next=0;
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
    unsigned result=library_ui_next==GROUPS?initialize_setup():initialize_group(library_ui_next);
    if(result==2)return;
    if(result!=1){library_ui_close();status=result;return;}
    if(++library_ui_next>GROUPS){
        library_ui_close();status=13;
    }
}
static void library_ui_title(void){
    if(library_ui_state==2){
        char progress[24]="Groups done: ";
        number(progress+13,library_ui_next);
        center(0,6,240,&FONT_S,save_pause?"Initializing library":"WAITING FOR IDLE",AMBER);
        center(0,32,240,&FONT_S,progress,C_WHITE);
    }else if(library_ui_state==1){
        center(0,6,240,&FONT_S,"Initialize User Library",AMBER);
        center(0,32,240,&FONT_S,library_ui_yes?"I have a backup: YES":"I have a backup: NO",C_WHITE);
    }else{
#ifdef SWARA_SCHED_TRACE
        center(0,6,240,&FONT_S,"Diagnostics build",AMBER);
#endif
        center(0,32,240,&FONT_S,"MontroneDSP " APP_VER,C_WHITE);
    }
}
static void library_ui_bottom(void){
    const char *row1=library_ui_state==2?"HOME to stop":
        library_ui_state==1?"K1 NO / YES   SEL OK":
        (library_pending() || !safe_sector())?"K4 Initialize Library":"K4 Library ready";
    const char *row2=library_ui_state==2?"Preserving valid sounds":
        library_ui_state==1?"Library + GLOBAL":"SELECT Timing / SEL Panic";
    center(0,10,240,&FONT_S,row1,AMBER);
    center(0,35,240,&FONT_S,row2,C_WHITE);
}
