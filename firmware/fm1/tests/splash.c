// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
#include <stdio.h>
#include <stdint.h>
#include <assert.h>
#include "splash_rom.h"
int main(void){
    puts("P6 240 240 255");
    unsigned i=0;
    for(int y=0;y<240;y++){
        unsigned width=0;
        while(width<240){
            assert(i+1<sizeof boot_rows);
            unsigned n=boot_rows[i++],index=boot_rows[i++];
            assert(n && width+n<=240 && index<sizeof boot_colors/2);
            uint16_t v=boot_colors[index];
            for(unsigned k=0;k<n;k++){putchar((v>>11)*255/31);putchar(((v>>5)&63)*255/63);putchar((v&31)*255/31);}
            width+=n;
        }
    }
    assert(i==sizeof boot_rows);
}
