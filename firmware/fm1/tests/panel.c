// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "render.c"
int main(void){
    for(int enc=0;enc<7;enc++){
        reset(0);
        Panel start=m;
        wheel(enc,50); Panel batched=m;
        m=start;for(int i=0;i<50;i++){wheel(enc,1);if(i==17)tick(90);}
        assert(!memcmp(&batched,&m,sizeof m));
        wheel(enc,-50);Panel end=m;m=batched;
        for(int i=0;i<50;i++)wheel(enc,-1);
        assert(!memcmp(&end,&m,sizeof m));
    }
    reset(0);Patch old=m.sound;
    wheel(1,1);assert(m.browse==1 && page()==LOAD);button(B_HOME);assert(!memcmp(&old,&m.sound,sizeof old));
    wheel(6,1);button(B_PLAY);wheel(1,1);button(B_SEL);assert(page()==DISCARD);
    button(B_HOME);assert(get(TM1)==1 && running());
    button(B_SAVE);wheel(0,-1);button(B_SEL);assert(m.slot==5 && m.bank[5].p[TM1]==1 && m.bank[0].p[TM1]==0);
    button(B_EDIT);wheel(2,-1);assert(page()==MATRIX);button(B_ENV);button(B_EDIT);assert(page()==MATRIX);
    wheel(5,1);assert(get(DST)==2);wheel(0,1);assert(get(DST)==1);
    key(0,1);button(B_SEQ);button(B_SEL);key(0,1);assert(held()==53 && m.stepMode);
    int white=0;for(int i=1;i<27;i++){int j=m.seq.step;key(i,1);if(j!=m.seq.step)white++;key(i,0);}
    assert(white==15 && m.seq.step==15);key(0,0);assert(!held());
    button(B_REC);key(1,1);key(1,1);assert(m.seq.step==0 && m.seq.data[15][0]==54);
    button(B_HOME);assert(!m.seq.rec && running() && held()==54);midi(144);midi(123);assert(held()==54 && !m.extHeld);
    button(B_GLO);wheel(4,1);button(B_HOME);wheel(0,1);assert(get(TEMPO)==120);
    midi(252);assert(!running() && held());midi(250);assert(running());button(B_GLO);button(B_GLO);button(B_SEL);
    assert(!held() && !running());key(1,0);
    reset(0);button(B_REC);assert(page()==STEPS && !m.seq.rec);button(B_SEQ);button(B_REC);
    assert(m.seq.rec==2);button(B_PLAY);key(3,1);assert(m.seq.data[0][0]==56);key(3,0);
    reset(1);button(B_SEQ);button(B_REC);
    for(int j=0;j<16;j++){key(7,1);key(7,0);assert(m.seq.step==(j+1)%16);}
    button(B_REC);button(B_SEQ);button(B_SEQ);wheel(3,1);
    key(9,1);assert(running() && generated()==62);
    key(7,1);advance();assert(generated()==60);key(7,0);advance();assert(generated()==62);
    key(9,0);assert(!running());wheel(3,1);key(8,1);key(8,0);advance();
    assert(running() && generated()==61);button(B_PLAY);assert(!running());
    m.seq.data[0][1]=2;m.seq.data[1][1]=1;button(B_PLAY);advance();assert(generated()==-1);
    for(int j=2;j<=16;j++)advance();
    assert(position()==0 && articulation()==2);
    wheel(5,2);advance();assert(position()==3);
    int tested=0;
    for(int style=0;style<2;style++){
        reset(style);
        for(int p=0;p<PAGES;p++){
            visit(p);
            for(int i=0;i<4;i++){
                int id=assignment(i);if(!id)continue;
                for(int v=specs[id].lo;v<=specs[id].hi;v+=(id==CUT?71:1)){
                    *param(id)=v;m.edited=id;
                    render(0);
                    if(overflows()){fprintf(stderr,"overflow %d %d %d %s\n",p,id,v,value(id,0));return 1;}
                    tested++;
                }
                *param(id)=specs[id].init;m.edited=0;
            }
        }
    }
    printf("PASS navigation, 700 detents, RAM bank, transport and ownership, %d value layouts\n",tested);
}
