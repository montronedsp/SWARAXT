/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
// One remembered MSB and LSB per physical input and channel, even in Omni.
// MSB+1 reserves zero for the panel default. Only the panel default can persist.
typedef struct { uint8_t msb,lsb; } ProgramBank;
static ProgramBank pc_bank[2][16];
static uint8_t pc_enabled,pc_factory,pc_pending,pc_id,pc_port;
static void program_reset(void){
    memset(pc_bank,0,sizeof pc_bank);
    pc_pending=0;
}
static void program_message(unsigned src,unsigned st,unsigned key,unsigned value);
static void program_apply(void);
#define MIDI_BANK(src,st,key,value) program_message(src,st,key,value)
#define MIDI_SELECT(src,st,key) program_message(src,st,key,0)
#define MIDI_APPLY() program_apply()
static void lost_trs_programs(void){
    if(pc_port==2)pc_pending=0;
    memset(pc_bank[1],0,sizeof pc_bank[1]);
}
#define MIDI_TRS_LOST() lost_trs_programs()
