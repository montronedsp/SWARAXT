# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Inspect the real host HAL output without normalization or silence trimming."""
from pathlib import Path
import numpy as np
from PIL import Image
import sys
import wave

base=Path(sys.argv[1])/'build/host'
ev=Path(sys.argv[2])
log=(ev/'song-host.log').read_text()
assert 'saved' not in log and log.count('MIDI out')==2
assert '90 60 100' in log and '80 60 0' in log
with wave.open(str(base/'song.wav')) as f:
    assert f.getframerate()==44100 and f.getsampwidth()==2 and f.getnchannels()==2
    a=np.frombuffer(f.readframes(f.getnframes()),dtype='<i2').astype('int32').reshape(-1,2)
assert np.array_equal(a[:,0],a[:,1])
x=a[:,0]
assert len(x)>390000 and abs(x).max()<29491
for name,left,right in [('Select',500,750),('Entry',830,895),('Seq',1500,3300),('Arp',4950,6000),
                        ('Recall',6450,6910),('Tail',8700,8900)]:
    y=x[left*441//10:right*441//10]
    peak=abs(y).max()
    print(name,len(y),'frames peak',peak,'RMS',round(np.sqrt(np.mean(y.astype(float)**2)),2),'DC',round(y.mean(),3))
    if name in ('Tail','Select'):
        assert peak==0
    else:
        assert peak>200
shots=sorted(base.glob('song-*.ppm'),key=lambda p:int(p.stem.split('-')[-1]))
assert len(shots)==17
for p in shots:
    im=Image.open(p)
    assert im.size==(240,240)
    im.save(p.with_suffix('.png'))
print('PASS 17 native Amber screens, stereo identity, no clipping, no MIDI from selector, silent release, no storage writes')
