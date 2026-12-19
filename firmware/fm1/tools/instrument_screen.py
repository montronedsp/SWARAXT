# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Compose the 240-pixel instrument panel from the released vector marks."""
import xml.etree.ElementTree as ET
import hashlib
import io
import math
from pathlib import Path
import subprocess
import sys
from PIL import Image

out=Path(sys.argv[1])
skin=Path(__file__).resolve().parents[3]/'resources/Skin/MidnightGold'
identities={
    'midnight_product_lockup':'6c05bf334685219c1d05c9bf02e7f508242171e57560f3fb971a323d79a4b30a',
    'product_wordmark':'29c6b72a05d09c7e371e18be844df6952e46960a0342413ead8112fe975e2862',
    'instrument_mark':'116e4a4c47bb266a8cc060b614aa29432aa546c0c55e98df3229320b6e72d057',
    'tagline':'ca5eee6bccbb9bf3606469b1a9c4a94645a7c5b09d216fbbe96e30bd21251db3',
    'svara_mark':'e3fac8a1002cd6b780b5c8693e88c8e29f0ff83aa830f2c458528885fb612657',
    'header':'d3af7dd57684c74b924e031f885831604fed2cae6e97e8e1d309f0853b2a7f3e'}
def logo(key,x,y,w,h):
    raw=(Path(sys.argv[2]) if key=='header' else skin/(key+'.svg')).read_bytes()
    if hashlib.sha256(raw).hexdigest()!=identities[key]:
        raise ValueError('unexpected vector '+key)
    if key=='header':
        # Keep the homepage outlines. Match the panel's gold ink and shaded facets.
        for old,new in [('ffffff','e7ca83'),('c8c8c8','c89432'),('d0d0d0','e7ca83'),('6a6a6a','8e6b29')]:
            raw=raw.replace(('#'+old).encode(),('#'+new).encode())
    node=ET.fromstring(raw)
    for k,v in zip(('x','y','width','height'),(x,y,w,h)):
        node.set(k,str(v))
    return ET.tostring(node,encoding='unicode')
def landscape(frame):
    # The ridges occlude the moving disc. Each reflection has its own phase.
    t=frame/36
    height=168+24*(1-t)**2
    strokes=[]
    for j,(x,width) in enumerate([(96,48),(102,30),(112,26),(106,19),(114,17),(120,7),(110,13),(116,7)]):
        a=max(0,min(1,3*t-.18*j))
        dx=(1-t)*math.sin(13*t+1.6*j)*7
        w=width*a*(1+.25*(1-t)*math.cos(19*t+2*j))
        if w>0:
            strokes.append(f'M{x+(width-w)/2+dx:.2f} {181+2*j+(j==7)}h{w:.2f}')

    # A quiet inlet at dusk, framed by receding ridges and two dark headlands.
    return f"""<defs>
      <linearGradient id="dusk" x2="0" y2="100%">
        <stop stop-color="#110b12"/><stop offset=".35" stop-color="#3c1b19"/>
        <stop offset=".74" stop-color="#af541d"/><stop offset="1" stop-color="#ed992f"/>
      </linearGradient>
      <radialGradient id="haze">
        <stop stop-color="#ffdc72"/><stop offset=".52" stop-color="#ffa62a" stop-opacity=".52"/>
        <stop offset="1" stop-color="#ec8322" stop-opacity="0"/>
      </radialGradient>
      <linearGradient id="lake" x2="0" y2="100%">
        <stop stop-color="#bd691e"/><stop offset=".38" stop-color="#61301a"/>
        <stop offset="1" stop-color="#130d11"/>
      </linearGradient>
    </defs>
    <rect y="129" width="240" height="51" fill="url(#dusk)"/>
    <ellipse cx="120" cy="170" rx="83" ry="36" fill="url(#haze)"/>
    <circle cx="120" cy="{height:.2f}" r="15" fill="#ffdb74"/>
    <path d="M66 158h46l-17 1z M135 163h51l-35 1z" fill="#ffd47a" opacity=".58"/>
    <path d="M0 164L44 153 65 162 71 160 91 169 99 167 119 177 149 161 155 163 186 151 211 162 240 154V186H0Z" fill="#a34917"/>
    <path d="M0 150L23 155 38 163 52 166 62 165 83 173 95 175 103 172 123 180 158 168 174 167 187 162 208 154 240 148V185H0Z" fill="#652d15"/>
    <path d="M0 153L26 164 55 170 80 178 98 180 114 183 144 178 170 174 190 166 204 165 221 160 240 156V189H0Z" fill="#31171a"/>
    <path d="M0 181H240V207H0Z" fill="url(#lake)"/>
    <path d="{''.join(strokes)}" stroke="#ffd679" stroke-width="1.15"/>
    <path d="M60 184h34m39 4h35m-84 3h22m27 3h13m-41 4h22" stroke="#d88632" stroke-width=".8"/>
    <path d="M0 161L19 168 27 172 45 175 59 181 87 185 63 187 93 193 110 201 138 201 153 195 183 191 152 188 179 183 197 180 217 169 240 163V206H0Z" fill="#160f12"/>
    <path d="M0 175L35 185 74 192 88 199 126 203 155 199 177 195 216 181 240 179V230H0Z" fill="#0f0b10"/>"""

def screen(frame):
    svg=['''<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="240" height="240" viewBox="0 0 240 240">
    <defs>
      <linearGradient id="glass" x2="0" y2="100%">
        <stop stop-color="#251820"/><stop offset=".18" stop-color="#130d14"/>
        <stop offset=".48" stop-color="#100b11"/><stop offset=".70" stop-color="#24111f"/>
        <stop offset="1" stop-color="#0e0a0f"/>
      </linearGradient>
      <linearGradient id="bar">
        <stop stop-color="#b9852b" stop-opacity="0"/><stop offset=".5" stop-color="#f7e8bd"/>
        <stop offset="1" stop-color="#b9852b" stop-opacity="0"/>
      </linearGradient>
    </defs>
    <rect width="240" height="240" fill="url(#glass)"/>
    <rect width="240" height="2" fill="url(#bar)"/>
    ''']
    svg.append(logo('header',42,10,156,35))
    svg.append('<path d="M22 51.5H218" stroke="url(#bar)" stroke-width=".7"/>')
    svg.extend([logo('instrument_mark',13,71,33,33),logo('product_wordmark',52,73,175,29),
                logo('tagline',58,114,124,15),landscape(frame),logo('svara_mark',104,205,32,17)])
    svg.append('<path d="M16 234.5H224" stroke="url(#bar)" stroke-width=".7"/></svg>')
    svgbytes=''.join(svg).encode()
    if frame==36:(out/'amber.svg').write_bytes(svgbytes)
    png=subprocess.check_output(['rsvg-convert','-w','960'],input=svgbytes)
    return Image.open(io.BytesIO(png)).convert('RGB').resize((240,240),Image.Resampling.LANCZOS)

def runs(data):
    x=0
    while x<len(data):
        end=x+1
        while end<len(data) and data[end]==data[x]:end+=1
        yield end-x;yield data[x];x=end

def palette(c):
    return ((c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31)

def emit(stream,ctype,name,data):
    print(f'static const {ctype} {name}[]={{',file=stream)
    for i in range(0,len(data),32):
        print(','.join(map(str,data[i:i+32]))+',',file=stream)
    print('};',file=stream)

panel=screen(36)
indexed=panel.quantize(240,dither=Image.Dither.NONE)
raw=indexed.getpalette()
colors=[(r>>3)<<11 | (g>>2)<<5 | b>>3 for r,g,b in zip(raw[0::3],raw[1::3],raw[2::3])]
rows=[]
offset=[]
for y in range(240):
    offset.append(len(rows))
    rows.extend(runs(indexed.crop((0,y,240,y+1)).tobytes()))
# Only this small window changes. Store independent frames for free seeking.
box=(80,150,160,202)
patches=[]
starts=[]
still=panel.crop(box).tobytes()
keys=indexed.crop(box).tobytes()
for i in range(36):
    rgb=screen(i).crop(box)
    frame=rgb.quantize(palette=indexed,dither=Image.Dither.NONE).tobytes()
    data=rgb.tobytes()
    frame=bytes(keys[j] if data[3*j:3*j+3]==still[3*j:3*j+3] else k for j,k in enumerate(frame))
    starts.append(len(patches))
    # Delta against the still, never against a previous frame. Only changed
    # spans are stored. The player can jump to any time without a catch-up.
    for j in range(0,len(frame),80):
        a,b=frame[j:j+80],keys[j:j+80]
        x=0
        while x<80:
            if a[x]==b[x]:
                x+=1
                continue
            start=x
            while x<80 and a[x]!=b[x]:x+=1
            patch=list(runs(a[start:x]))
            patches.extend([start,len(patch),*patch])
        patches.append(255)
assert max(offset)<65536
with (out/'splash_rom.h').open('w') as stream:
    print('// Copyright 2026 MontroneDSP. SWARA XT hardware display.\\n#pragma once',file=stream)
    for name,data in [('boot_colors',colors),('boot_offsets',offset)]:
        emit(stream,'uint16_t',name,data)
    emit(stream,'uint8_t','boot_rows',rows)
    emit(stream,'uint32_t','sun_offsets',starts)
    emit(stream,'uint8_t','sun_rows',patches)
indexed.putpalette([v for c in colors for v in palette(c)])
indexed.convert('RGB').save(out/'amber.png')
print('Amber splash',len(rows)+len(patches)+2*(len(colors)+2*len(starts)+len(offset)),'ROM bytes')
