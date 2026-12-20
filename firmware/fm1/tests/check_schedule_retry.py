# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Emit a RAM-only test of the actual USB retry admission and delay loop."""
from pathlib import Path
src=Path(__file__).resolve().parents[1]
usb=(src/'platform/firmware/src/usb.c').read_text()
clouds=(src/'device/clouds_audio.h').read_text()
platform=(src/'platform/firmware/src/platform.c').read_text()
assert platform.index('normal_retry=1;') < platform.index('usb_retry(fm1_ms);') < platform.index('normal_retry=0;')
print(r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#define SWARA_SCHED_RETRY 1
enum { S_POWER,S_INTRUSBE,S_INTRTX1E,S_INTRTX2E,S_INTRRX1E,S_INTRRX2E };
static struct { unsigned up,detached,timeouts,retries; } usb;
static unsigned normal_retry, resets, attaches, writes, original, serviced, ep0buf;
static uint32_t now, start, cloud_posted, cloud_done;
static void fm1_usb_reset(void){++resets;start=now;}
static void fm1_usb_attach(unsigned buf){assert(!buf && now-start>=600000u);++attaches;}
static void sie_wr(int r,int v){assert(r==(int)(writes%6));++writes;(void)v;}
static void fm1_usb_ep_enable(int v){assert(v==31);}
static void fm1_delay_ms(unsigned ms){assert(ms==25);++original;now+=600000;}
static uint32_t trial_ticks(void){
    // Inject four hardware posts crossing the 32-bit timer boundary.
    now+=100;
    if(now-start>=1000+139320*cloud_posted && cloud_posted<4){
        assert(cloud_done==cloud_posted);
        ++cloud_posted;
    }
    return now;
}
static void cloud_service(void){
    assert(normal_retry && !usb.up && cloud_done+1==cloud_posted);
    now+=22000;++serviced;++cloud_done;
}
''')
print(clouds[clouds.index('static void retry_settle(void){'):clouds.index('\n#endif',clouds.index('static void retry_settle(void){'))])
print(usb[usb.index('static void usb_start(void)'):usb.index('static void usb_detach(void)')])
print(r'''
int main(void){
    usb_start();assert(original==1 && usb.up && serviced==0);
    usb.up=0;usb_retry(1000);assert(original==2 && !serviced); // recovery path
    normal_retry=1;usb_retry(2000);assert(resets==2);
    usb.up=0;usb.detached=1;usb_retry(2000);assert(resets==2);
    usb.detached=0;usb_retry(1999);assert(resets==2);
    now=UINT32_MAX-9000;usb_retry(2000);
    assert(serviced==4 && cloud_done==4 && now-start>=600000u && now-start<601000u);
    assert(resets==3 && attaches==3 && original==2 && writes==18 && usb.retries==2);
    puts("PASS simulated USB reset, boot/recovery bypass, retry cadence, cable states, four jobs, wrap and full 25 ms minimum");
}
''')
