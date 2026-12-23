/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once

static void global_edit(unsigned p,int select,const int *d){
    if(p==GLOBAL){
        if(d[0])filter_select(d[0]);
        if(d[1])fx_lock=d[1]>0;
        if(d[2])seq_lock=d[2]>0;
    }else if(p==G_MIDI){
        uint8_t previous=cfg.ch;
        if(d[0]){
            if(!quiet() || fm1_in.notes || midi_sustain || any_midi() || seq_owned)status=8;
            else cfg.ch=vary(cfg.ch,d[0],16);
        }
        if(previous!=cfg.ch || d[1] || d[2])program_reset();
        if(d[1])pc_enabled=d[1]>0;
        if(d[2])pc_factory=d[2]>0;
        if(d[3])send_sequence=d[3]>0;
    }else if(p==G_CLOCK){
        if(d[0])cfg.internal=d[0]>0;
        if(d[1]){
            if(clk_ext())status=6;
            else {
                cfg.tempo=limit((int)cfg.tempo+d[1],40,240);
#ifdef SWARA_F12_RC
                preferred_tempo=cfg.tempo;
#endif
            }
        }
        if(d[2])cfg.click=d[2]>0;
#ifdef SWARA_F12_RC
    }else if(p==PANIC)library_ui_edit(select,d);
#else
    }else if(p==PANIC && select)page_to(TIMING);
#endif
}
static void global_strip(unsigned p,const char **labels,const char **v){
    if(p==GLOBAL){
        labels[0]="FILTER";labels[1]="FX LK";labels[2]="SQ LK";labels[3]="--";
        v[0]=filter_patch.on?"CLS":"Dry";v[1]=fx_lock?"On":"Off";v[2]=seq_lock?"On":"Off";v[3]="--";
    }else if(p==G_MIDI){
        labels[1]="PC";labels[2]="BANK";labels[3]="OUT";
        v[1]=pc_enabled?"On":"Off";v[2]=pc_factory?"Fact":"User";v[3]=send_sequence?"Seq":"Off";
    }else if(p==G_CLOCK){
        labels[0]="SYNC";labels[1]="BPM";labels[2]="CLICK";labels[3]="--";
        v[0]=v[1];v[1]=v[2];v[2]=v[3];v[3]="--";
    }
}
static void global_title(unsigned p){
#ifdef SWARA_F12_RC
    if(p==PANIC){library_ui_title();return;}
#endif
#ifndef SWARA_F12_RC
    center(0,6,240,&FONT_S,p==GLOBAL?"PERFORMANCE":p==G_MIDI?"MIDI":p==G_CLOCK?"CLOCK":"SYSTEM",AMBER);
#endif
    center(0,32,240,&FONT_S,p==GLOBAL?(filter_patch.on?"CLASSIC / FX + SEQ LOCK":"DRY / FX + SEQ LOCK"):
           p==G_MIDI?"PC bank / Seq USB out":p==G_CLOCK?"Auto follows MIDI":"SELECT  Timing",C_WHITE);
}
