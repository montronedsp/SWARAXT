# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Compile original 240x240 pixel art and the SWARA website header for RGB565."""
from pathlib import Path
import hashlib
import random
import math
import subprocess
import sys
import io
from PIL import Image

out=Path(sys.argv[1])
svg=Path(sys.argv[2])
if hashlib.sha256(svg.read_bytes()).hexdigest()!='d3af7dd57684c74b924e031f885831604fed2cae6e97e8e1d309f0853b2a7f3e':
    raise ValueError('wrong website lockup')
rng=random.Random(91410)
# Indigo sky, violet rock faces and amber reflected light.
colors='100f2b 181640 221e51 2e2664 44317c 613e91 8e4a95 b5538b e56580 ff886b ffa351 ffc750 ffe694 fff9db 86e4dc 49a8c9 35508e 242f68 161937 0c1026 4c609b ff526a'.split()
pal=[tuple(bytes.fromhex(c)) for c in colors]
pixels=[[0]*240 for _ in range(240)]
def rect(x,y,w,h,c):
    for j in range(max(y,0),min(y+h,240)):
        for i in range(max(x,0),min(x+w,240)):pixels[j][i]=c
def line(x,y,x2,y2,c):
    n=max(1,abs(x2-x),abs(y2-y))
    for j in range(n+1):rect(round(x+(x2-x)*j/n),round(y+(y2-y)*j/n),1,1,c)
def star(x,y,r):
    rect(x-r,y,2*r+1,1,14);rect(x,y-r,1,2*r+1,14)
    if r>2:rect(x-1,y-1,3,3,13)
    rect(x,y,1,1,13)
for y in range(178):
    c=sum(y>=b for b in [34,58,81,105,117,129,139,149,158,168])
    rect(0,y,240,1,c)
for _ in range(130):
    x=rng.randrange(240);y=rng.randrange(126)
    if 18<x<221 and 8<y<52:continue
    rect(x,y,1,1,rng.choice([5,6,14,15,20]))
for x,y,s in [(16,25,3),(225,42,2),(39,50,1),(182,10,1),(188,50,3),(12,115,2),(60,125,2),(227,132,2),(171,138,1)]:star(x,y,s)
for x,y in [(25,62),(161,44),(208,128)]:
    for i in range(13):rect(x+i*2,y-i,2,1,14 if i<3 else 15 if i<7 else 20)
# Setting sun with visible scan lines, behind distant banks of clouds.
for y in range(119,178):
    w=math.floor(math.sqrt(max(0,39**2-(y-158)**2)))
    if y in (150,156,162,163,169,170,175,176):continue
    rect(120-w,y,w*2+1,1,13 if y<129 else 12 if y<142 else 11 if y<156 else 10)
for x,y,w in [(0,127,33),(21,132,37),(72,141,22),(147,134,40),(193,130,55),(169,141,61),(7,147,72),(92,152,32),(138,147,37)]:
    for _ in range(6):
        a,b=rng.randrange(w),rng.randrange(2,8)
        rect(x+a,y-b,rng.randrange(5,16),b,7 if y<140 else 8)
    rect(x,y,w,2,10);rect(x+6,y+4,w//2,1,11)
def ridge(points,col,lit,seed):
    r=random.Random(seed)
    for (x,y),(xx,yy) in zip(points,points[1:]):
        for i in range(x,xx):
            j=round(y+(yy-y)*(i-x)/(xx-x))+r.choice([0,0,0,0,-1,1])
            rect(i,j,1,179-j,col)
            if (i<120)==(yy>y):
                rect(i,j,1,r.randint(1,5),lit)
ridge([(0,141),(23,150),(45,141),(64,161),(74,153),(99,171),(114,163),(134,174),(161,151),(174,158),(201,139),(240,153)],5,7,9)
ridge([(0,132),(28,151),(39,147),(60,165),(74,163),(91,177),(141,178),(170,159),(181,162),(210,142),(240,151)],17,16,10)
# A little port cuts into the horizon. Two radio towers carry signal lights.
for x in range(0,240,4):
    if 94<x<143:continue
    h=rng.randint(2,10);rect(x,178-h,4,h,18)
    if x%3:rect(x,180-h,2,1,11)
for x,y in [(47,130),(198,125)]:
    line(x,y,x-5,173,18);line(x,y,x+5,173,18)
    for j in range(y+13,173,6):
        d=(j-y)//8;rect(x-d,j,2*d+1,1,18);line(x-d,j,x+d,j+6,18)
    rect(x-1,y-1,3,3,21);rect(x,y,1,1,13)
# Lake, reflected sky and broken sunlight.
for y in range(178,240):
    rect(0,y,240,1,16 if y<186 else 17 if y<198 else 2 if y<214 else 1)
    w=35-(y-178)//3
    for _ in range(7):
        x=rng.randint(-w,w);rect(120+x,y,rng.randint(2,13),1,7 if abs(x)>w//2 else rng.choice([8,10,11,12]))
    for _ in range(7):
        x=rng.randrange(240)
        if abs(x-120)>47:rect(x,y,rng.randrange(3,10),1,rng.choice([17,16,20,5]))
rect(83,178,77,1,11)
for side in (0,1):
    for i in range(118):
        x=i if side==0 else 239-i
        j=177+round(i*.3+4*math.sin(i*.07+side))+rng.randint(-1,1)
        rect(x,j,1,240-j,18)
    for i in range(0,101,5):
        h=max(3,round((104-i)*rng.uniform(.22,.55)))
        x=i if side==0 else 239-i
        y=189+i//4
        rect(x,y-h,2,h,19)
        for k in range(3,h):
            w=int(k*.18*(.55+(k%7)/12))
            rect(x-w,y-h+k,2*w+1,1,19)
    for i in range(120):
        x=i if side==0 else 239-i
        j=193+int(i*.25)+rng.randint(-2,1)
        rect(x,j,1,240-j,19)
rect(0,222,240,18,19)
# Custom italic bitmap lettering. Individual pixel bevels surround a double shadow.
font={
'S':['0111111','1111111','1100000','1100000','0111110','0000011','0000011','1111111','1111110'],
'W':['1100011','1100011','1100011','1100011','1101011','1101011','1111111','1110111','1100011'],
'A':['0011100','0111110','1110111','1100011','1100011','1111111','1111111','1100011','1100011'],
'R':['1111110','1111111','1100011','1100011','1111110','1111100','1101110','1100111','1100011'],
'F':['11111','11111','11000','11000','11110','11110','11000','11000','11000'],
'M':['1100011','1110111','1111111','1111111','1101011','1100011','1100011','1100011','1100011']}
def title(word,x,y,w,h,body,shade):
    face=set()
    for ch in word:
        for j,row in enumerate(font[ch]):
            for i,v in enumerate(row):
                if v=='1':
                    for r in range(h):
                        for u in range(w):
                            yy=h*j+r
                            face.add((x+i*w+u+(h*9-1-yy)//4,y+yy))
        x+=(len(row)+1)*w
    def border(offset,r,color):
        for i,j in face:rect(i-offset//3-r,j+offset-r,2*r+1,2*r+1,color)
    border(6,3,19);border(3,3,19);border(0,3,19)
    border(5,1,shade);border(3,1,shade);border(0,1,19)
    for i,j in face:
        c=body[(j-y)*len(body)//(9*h)]
        if (i,j-1) not in face:c=13
        elif (i,j+1) not in face:c=shade
        rect(i,j,1,1,c)
title('SWARA',17,63,5,5,[13,13,12,12,11,11,10,10,9],7)
title('FM',173,102,3,3,[13,14,14,15],16)
star(18,76,3);star(170,64,3);star(220,108,2)
# Original website lockup, rendered at native panel width. No custom type substitution.
raw=subprocess.check_output(['rsvg-convert','-w','176',str(svg)])
logo=Image.open(io.BytesIO(raw)).convert('RGBA')
for y in range(logo.height):
    for x in range(logo.width):
        r,g,b,a=logo.getpixel((x,y))
        if a<64:continue
        color=tuple((a*v+(255-a)*bg)//255 for v,bg in zip((r,g,b),pal[0]))
        v=round(sum(color)/3/17)*17
        grey=(v,v,v)
        if grey not in pal:pal.append(grey)
        pixels[y+7][x+32]=pal.index(grey)
# Hand-set small pixel caption and two amber rules at the water's edge.
tiny={
    '5':[31,16,30,1,1,17,14], '7':[31,1,2,4,8,8,8],
    'F':[31,16,16,30,16,16,16], 'A':[14,17,17,31,17,17,17],
    'C':[15,16,16,16,16,16,15], 'T':[31,4,4,4,4,4,4],
    'O':[14,17,17,17,17,17,14], 'R':[30,17,17,30,20,18,17],
    'Y':[17,17,17,10,4,4,4], 'S':[15,16,16,14,1,1,30],
    'U':[17,17,17,17,17,17,14], 'N':[17,25,25,21,19,19,17],
    'D':[30,17,17,17,17,17,30], ' ':[0]*7}
for i,ch in enumerate("57 FACTORY SOUNDS"):
    for j,bits in enumerate(tiny[ch]):
        for k in range(5):
            if bits&(16>>k):rect(53+8*i+k,222+j,1,1,12)
for x in (22,193):
    rect(x,225,25,1,5);rect(x+11,224,3,3,10)
# Native strip decoder consumes one count and one palette index per horizontal run.
def pack(c):
    r,g,b=c
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
def runs(row):
    a=0
    while a<len(row):
        b=a+1
        while b<len(row) and row[b]==row[a]:b+=1
        yield b-a;yield row[a];a=b
rows=[list(runs(row)) for row in pixels]
assert len(pal)<256 and all(sum(r[::2])==240 for r in rows)
def numbers(a):return ','.join(map(str,a))
(out/'splash_rom.h').write_text('// Copyright 2026 MontroneDSP. Original pixel landscape and site header.\n#pragma once\n'
    +'static const uint16_t boot_colors[]={'+numbers(map(pack,pal))+'};\n'
    +'static const uint8_t boot_rows[]={\n'+',\n'.join(map(numbers,rows))+'\n};\n')
print('Splash',sum(map(len,rows))+2*len(pal),'ROM bytes')
