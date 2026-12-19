// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#define SWARA_F07
static unsigned fm1_ms,clk_run,clk_req,ext,blits,w,h;
static struct {unsigned notes;} fm1_in;
static struct {unsigned count;} mono;
static int clk_ext(void){return ext;}
static uint16_t cv_px[240*64],display[240*240];
static uint16_t swap16(uint16_t c){return (c<<8)|(c>>8);}
static void cv_begin(unsigned x,unsigned y,int bg){
    assert(x*y<=240*64 && bg==0);w=x;h=y;
    memset(cv_px,0,w*h*2);
}
static void cv_blit(unsigned x,unsigned y){
    assert(x+w<=240 && y+h<=240);
    for(unsigned i=0;i<h;i++)memcpy(display+240*(i+y)+x,cv_px+w*i,w*2);
    ++blits;
}
#include "splash.h"
int main(void){
    splash_start=0xfffffe00u;
    for(unsigned i=0;i<=36;i++){
        fm1_ms=splash_start+40*i;
        assert(splash_draw(i==0));
        unsigned saved=blits;
        assert(splash_draw(0) && saved==blits);
        for(unsigned j=0;j<240*240;j++){
            unsigned v=swap16(display[j]);putchar((v>>11)*255/31);putchar(((v>>5)&63)*255/63);putchar((v&31)*255/31);
        }
    }
    uint16_t still[240*240];
    memcpy(still,display,sizeof still);
    fm1_ms=splash_start+560;
    assert(splash_draw(1) && memcmp(still,display,sizeof still));
    fm1_ms=splash_start+1620;
    assert(splash_draw(0) && !memcmp(still,display,sizeof still));
    unsigned saved=blits;
    fm1_ms=splash_start+1899;assert(splash_draw(0) && saved==blits);
    fm1_ms++;assert(!splash_draw(0));
    fm1_ms=splash_start+700;
    for(int i=0;i<6;i++){
        splash_active=1;fm1_in.notes=i==0;mono.count=i==1;clk_run=i==2;clk_req=i==3;ext=i==4;splash_moved=i==5;
        assert(!splash_draw(0) && !splash_active && saved==blits);
    }
    fprintf(stderr,"PASS 37 absolute-time frames, wrap, no busy redraw, hold, timeout and six immediate skips\n");
}
