/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
 * On demand only. Hold one block across pages, even if a new peak occurs
 * while LCD DMA yields to another worker. Normal TIMING stays the default. */
#pragma once
static TraceRecord trace_view;
static void trace_turn(void){
    if(!trace_page)trace_view=trace_peak;
    trace_page=(trace_page+1u)%4u;
}
static void trace_value(unsigned y,const char *label,uint32_t value){
    char digits[11],*end=digits+10;
    *end=0;
    do{*--end=(char)('0'+value%10);value/=10;}while(value);
    cv_text(6,y,&FONT_S,label,AMBER);
    cv_text(234-text_w(&FONT_S,end),y,&FONT_S,end,C_WHITE);
}
static const char *trace_name(unsigned i){
    static const char *const names[]={"Loop","Platform","USB retry","ADC","Clock","Keys",
        "Controls","MIDI","Snapshot","LED","Draw","Clear","Text","Blit","LCD idle","DMA wait"};
    return names[i];
}
static void trace_rows(int help){
    const TraceRecord *r=&trace_view;
    const TraceHeader *h=&r->header;
    if(trace_page==3){
        static const char *const why[]={"No refusal","Wet ISR","Wet LAG","Wet CPU","Load limit","Overrun"};
        unsigned reason=trace_first;
        if(!help){
            trace_value(3,why[reason],reason?trace_id:0);
            trace_value(29,reason?trace_name(trace_location):"First us",reason?trace_ticks/24u:0);
        }else{
            trace_value(1,"Wet faults",trace_counts[1]+trace_counts[2]+trace_counts[3]);
            trace_value(24,"Load / IRQ",trace_counts[4]+trace_counts[5]);
        }
    }else if(!r->owned){
        if(!help)center(0,20,240,&FONT_S,"No completed job",C_WHITE);
    }else if(trace_page==1){
        if(!help){
            trace_value(3,"Post us",(h->post-h->app)/24u);
            trace_value(29,"IRQ end us",(h->irq-h->app)/24u);
        }else{
            trace_value(1,"Entry us",(r->enter-h->app)/24u);
            trace_value(24,"End us",(r->end-h->app)/24u);
        }
    }else{
        if(!help){
            trace_value(3,r->valid?(h->overrun?"IRQ late":"Valid job"):"Invalid job",h->id);
            trace_value(29,"Done us",(r->published-h->app)/24u);
        }else{
            trace_value(1,trace_name(h->stage),(r->enter-h->irq)/24u);
            char flags[]="T5 - -";
            if(h->services&1)flags[3]='U';
            if(h->services&2)flags[5]='T';
            trace_value(24,flags,h->timer/24u);
        }
    }
}
