/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include "splash_rom.h"
// Poll and publish between strips. A key, transport message or control
// skips the artwork without consuming the event or delaying audio.
static int splash_active=1;
static int splash_moved;
static uint32_t splash_start;
#ifdef SWARA_F12_STARTUP
static int splash_sync_pending;
#endif
#ifdef SWARA_F07
// Base strip and independent delta, addressed by time rather than frame count.
// The audio interrupt never touches the canvas or consults the animation ROM.
static void section_rows(unsigned left,unsigned top,unsigned width,unsigned height){
    cv_begin(width,height,0);
    for(unsigned row=0;row<height;row++){
        uint16_t *dst=cv_px+width*row;
        const uint8_t *src=boot_rows+boot_offsets[top+row];
        unsigned x=0;
        while(x<left+width){
            unsigned end=x+*src++;
            uint16_t color=swap16(boot_colors[*src++]);
            if(x<left)x=end<left?end:left;
            while(x<end && x<left+width){dst[x-left]=color;++x;}
        }
    }
}
static void sunrise(unsigned frame,unsigned first){
    unsigned width=first?240:80;
    section_rows(first?0:80,150,width,52);
    const uint8_t *delta=frame==36?0:sun_rows+sun_offsets[frame];
    for(unsigned row=0;delta && row<52;row++){
        uint16_t *dst=cv_px+width*row+(first?80:0);
        unsigned x;
        while(*delta!=255){
            x=*delta++;
            unsigned count=*delta++;
            while(count){
                unsigned n=*delta++;
                uint16_t color=swap16(boot_colors[*delta++]);
                while(n--)dst[x++]=color;
                count-=2;
            }
        }
        ++delta;
    }
    cv_blit(first?0:80,150);
}
static void glint(unsigned frame){
    // One diagonal sweep on the gold lettering. Keep the sky and blacks fixed.
    const uint8_t *p=boot_rows+boot_offsets[70];
    cv_begin(240,36,0);
    for(int y=0;y<36;y++){
        int center=(int)frame*12-126-y/2;
        for(int x=0;x<240;){
            int end=x+*p++;
            unsigned c=boot_colors[*p++];
            while(x<end){
                int dx=x-center;
                unsigned v=c;
                if(dx>-26 && dx<26 && c>=0x5800){
                    unsigned a=26-(dx<0?-dx:dx);
                    unsigned r=c>>11,g=(c>>5)&63,b=c&31;
                    r+=((31-r)*a)>>5;g+=((63-g)*a)>>5;b+=((31-b)*a)>>5;
                    v=(r<<11)|(g<<5)|b;
                }
                cv_px[240*y+x++]=swap16(v);
            }
        }
    }
    cv_blit(0,70);
}
#endif
static int splash_draw(unsigned force){
    if(!splash_active)return 0;
    if(splash_moved || fm1_in.notes || mono.count || clk_run || clk_req ||
       clk_ext() || fm1_ms-splash_start>=1900u){
#ifdef SWARA_F12_STARTUP
        startup_cancel();
#endif
        splash_active=0;return 0;
    }
#ifdef SWARA_F12_STARTUP
    startup_fill();
#endif
#ifndef SWARA_F07
    if(force){
        const uint8_t *p=boot_rows;
        for(unsigned y=0;y<240;y+=40){
            cv_begin(240,40,0);
            unsigned pos=0;
            while(pos<240*40){
                unsigned n=*p++;
                uint16_t value=swap16(boot_colors[*p++]);
                for(unsigned j=0;j<n;++j)cv_px[pos++]=value;
            }
            cv_blit(0,y);
        }
    }
#else
    static unsigned shown;
    unsigned frame=(fm1_ms-splash_start)/40;
#ifdef SWARA_F12_STARTUP
    if(splash_sync_pending)frame=0;
#endif
    if(frame>36)frame=36;
    if(force || shown!=frame){
        // The first transfer already has the correct sun position. Never flash
        // the end frame while the rest of the display is being initialized.
        if(force){
            for(unsigned y=0;y<150;y+=50){
                section_rows(0,y,240,50);cv_blit(0,y);
            }
        }
        sunrise(frame,force);
#ifdef SWARA_F12_RC
        if(force){
            section_rows(0,202,240,38);
            // Product and release candidate sit under the approved artwork.
            cv_text(16,12,&FONT_S,"FM-1",AMBER);
            const char *version="1.0.0-rc.1";
            cv_text(224-text_w(&FONT_S,version),12,&FONT_S,version,AMBER);
            cv_blit(0,202);
        }
#else
        if(force){section_rows(0,202,240,38);cv_blit(0,202);}
#endif
        if(frame>=8 && (force || shown<34))glint(frame);
        shown=frame;
    }
#endif
#ifdef SWARA_F12_STARTUP
    // Draw frame zero while the jack switch settles, without blocking
    // transport or MIDI. At most 200 ms; a plugged/unknown jack stays silent.
    if(splash_sync_pending &&
       (startup_audio.done || startup_audio.jack==JACK_BLOCKED ||
        startup_audio.jack==JACK_READY || fm1_ms-splash_start>=200u)){
        splash_start=fm1_ms;
        splash_sync_pending=0;
        startup_begin();
    }
#endif
    return 1;
}
