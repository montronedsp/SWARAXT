/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
 * Native 44.1 kHz Fine delay. The pinned board ROM defines time, never
 * the storage clock. No sample-rate conversion, quantizer or held return. */
#pragma once
enum { DLY_WORDS=49664, DLY_FADE=512, DLY_ONE=16384 };
typedef struct {
    unsigned frames;
    int frac,left,right; // Q14 distance and two outer cubic weights
} DelayTap;
typedef struct {
    DelayTap current,next;
    unsigned age,fade,period;
    int mix,feedback,loop,dub;
} FineDelay;
typedef struct { int wet,loop; } DelayRead; // five sub-code bits

static inline int delay_program(unsigned p){
    return (p>=FX_DELAY && p<=FX_DUB) || (p>=FX_16 && p<=FX_3_16);
}
static inline DelayTap delay_tap(unsigned duration,unsigned decimate){
    // ROM extrema 1960..44135 native frames. Max 992640285 fits uint32.
    unsigned n=duration*decimate*22491u;
    unsigned whole=n/20000u;
    int f=(int)(((n-whole*20000u)*DLY_ONE+10000u)/20000u);
    int q=(f*(DLY_ONE-f)+8192)>>14;
    int a=-(q*(2*DLY_ONE-f)+49152)/98304;
    int b=-(q*(DLY_ONE+f)+49152)/98304;
    DelayTap tap={whole,f,a,b};
    return tap;
}
static inline void delay_configure(FineDelay *d,const FxUnit *u){
    // Finish each two-head handoff. At the next control boundary take
    // the most recent request, with no queue of obsolete modulation.
    unsigned period=u->duration*u->decimate;
    if(d->fade || d->period==period)return;
    d->period=period;
    DelayTap tap=delay_tap(u->duration,u->decimate);
    if(!d->current.frames){
        d->current=tap;d->mix=u->y;d->feedback=u->feedback;
    }else if(d->current.frames!=tap.frames || d->current.frac!=tap.frac){
        d->next=tap;d->fade=DLY_FADE;
    }
}
static inline unsigned delay_back(unsigned pos,unsigned distance){
    return pos<distance?pos+DLY_WORDS-distance:pos-distance;
}
static inline DelayRead delay_read(const int16_t *line,unsigned pos,unsigned age,const DelayTap *t){
    unsigned k=t->frames;
    // Ignore stale RAM since reset. Never bulk-clear the long line in an IRQ.
    if(age+1<k){DelayRead zero={0,0};return zero;}
    unsigned i=delay_back(pos,k-1);
    int a=line[i];i=i?i-1:DLY_WORDS-1;
    int b=age>=k?line[i]:0;i=i?i-1:DLY_WORDS-1;
    int c=age>k?line[i]:0;i=i?i-1:DLY_WORDS-1;
    int e=age>k+1?line[i]:0;
    // Convex linear feedback cannot overshoot. For the audible return use
    // third-order Lagrange interpolation. Corrections vanish on constants
    // and ramps. Q14 sum of absolute weights <= 1.251, below 672M at rail.
    int linear=b*DLY_ONE+(c-b)*t->frac;
    int wet=linear+(a-2*b+c)*t->left+(b-2*c+e)*t->right;
    DelayRead r={(wet+256)>>9,(linear+256)>>9};
    return r;
}
static inline int delay_slew(int v,int goal){return v+(v<goal)-(v>goal);}
static inline int delay_scale(int x,int gain){
    // Round to the nearest code symmetrically. Q5 * Q8, |product| < 336M.
    int n=x*gain;
    return (n+4096+(n>>31))>>13;
}
static inline int delay_tick(FineDelay *d,int16_t *line,FxUnit *s,int n){
    if(!d->current.frames)return n; // waiting for first control boundary
    unsigned pos=s->write;
    DelayRead v=delay_read(line,pos,d->age,&d->current);
    if(d->fade){
        DelayRead w=delay_read(line,pos,d->age,&d->next);
        int k=DLY_FADE-(int)--d->fade;
        // |difference| < 2,625,000 in Q5. Times 512 fits signed int.
        v.wet+=((w.wet-v.wet)*k+256)>>9;
        v.loop+=((w.loop-v.loop)*k+256)>>9;
        if(!d->fade)d->current=d->next;
    }
    d->mix=delay_slew(d->mix,s->y);
    d->feedback=delay_slew(d->feedback,s->feedback);
    // Musical damping only. The first plain/FB/sync echo is unfiltered.
    // Dub darkens each repeat. Truncate the distance to the goal so a
    // silent pole always drains, even when only one fractional bit remains.
    int dub=s->program==FX_DUB;
    d->loop=v.loop+fm_trunc((d->loop-v.loop)*(dub?160:32),8);
    if(dub){
        d->dub=v.wet+fm_trunc((d->dub-v.wet)*160,8);
        v.wet=d->dub;
    }
    int fb=delay_scale(d->loop,d->feedback);
    // At 255/256 rounding alone can sustain a nonzero fixed point.
    // Limit feedback to strictly less than the source in integral codes.
    if(fb>0)fb-=fb*32>=d->loop;
    else if(fb<0)fb+=fb*32<=d->loop;
    line[pos]=(int16_t)fx_clip(n+fb,-32768,32767);
    s->write=pos+1==DLY_WORDS?0:pos+1;
    if(d->age<DLY_WORDS)++d->age;
    return fx_clip(n+delay_scale(v.wet,d->mix),-32768,32767);
}
