# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path
from PIL import Image,ImageChops
import sys
n=240*240*3
raw=sys.stdin.buffer.read()
assert len(raw)==37*n
frames=[Image.frombytes("RGB",(240,240),raw[i:i+n]) for i in range(0,len(raw),n)]
assert frames[-1].tobytes()==Image.open("amber.png").convert("RGB").tobytes()
assert len(set(f.tobytes() for f in frames))>=35
for f in frames:
    diff=ImageChops.difference(frames[-1],f)
    for box in [(0,70,240,106),(80,150,160,202)]:diff.paste((0,0,0),box)
    assert not diff.getbbox()
frames[0].save("Amber-sunrise.gif",save_all=True,append_images=frames[1:],loop=0,duration=[40]*36+[460],optimize=False)
for i in [0,10,20,36]:frames[i].save(f"sun-{i}.png")
