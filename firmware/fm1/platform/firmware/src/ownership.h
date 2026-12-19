/* SPDX-License-Identifier: GPL-3.0-only
 * Source and channel ownership for the diagnostic sine. Sustain stays global as in Dinghy.
 * USB and TRS each own sixteen channel bits per pitch. Local key counts live separately. */
static uint32_t incoming[128],pedal_sources;
// The instrument has one sustain bus. Releasing a pedal on a second
// input or channel must not lift the first controller's pedal.
static void incoming_pedal(uint32_t owner,int down){
    if(down)pedal_sources|=owner;
    else pedal_sources&=~owner;
    if(midi_sustain!=(pedal_sources!=0))mk_pedal(pedal_sources!=0);
}
static uint32_t channel_bit(uint32_t src,uint32_t st){
    return 1u<<((src==2u?16u:0u)+(st&15u));
}
static int any_midi(void){
    uint32_t i;
    for(i=0;i<128u;i++)if(incoming[i])return 1;
    return 0;
}
static void incoming_note(uint32_t owner,uint32_t note,uint32_t vel){
    if(note>=128u)return;
#ifdef SWARA_F01_D
    if(!note)return; // The mono stack reserves zero for no pitch.
#endif
    if(vel){incoming[note]|=owner;mk_note(1,note,vel);}
    else if(incoming[note]&owner){incoming[note]&=~owner;mk_note(0,note,0);}
}
static void clear_owner(uint32_t owner){
    uint32_t i;
    for(i=0;i<128u;i++)if(incoming[i]&owner){
        incoming[i]&=~owner;
        if(!incoming[i])midi_release(i);
    }
    incoming_pedal(owner,0);
}
static void clear_all(void){
    uint32_t i;
    for(i=0;i<128u;i++)incoming[i]=0;
    pedal_sources=0;mk_panic();all_off();
}
