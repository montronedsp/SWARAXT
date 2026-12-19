# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Review reel and dry regressions from the host HAL, no gain adjustment."""
from pathlib import Path
import csv
import hashlib
import re
import sys
import wave
import numpy as np

out, ev, baseline = map(Path, sys.argv[1:])
host = out / 'build/host'
for name, source in [('boot', 'PLAY-from-boot'), ('matched', 'Matched-Classic')]:
    raw = (host / f'{name}.wav').read_bytes()
    assert raw == (baseline / 'Audio' / f'{source}.wav').read_bytes()
    with wave.open(str(host / f'{name}.wav')) as w:
        assert w.getframerate() == 44100 and w.getnchannels() == 2 and w.getnframes() == 242432
    print('PASS FX off',name, '242432 frames identical to F07-R1', hashlib.sha256(raw).hexdigest())
programs = ['Off','Distortion','Crush','Comb +','Comb -','Ring Mod','Delay','Delay FB',
            'Delay Dub','Crush Delay FB','Crush Delay Dub','Delay 1-16','Delay 1-12',
            'Delay 1-8','Delay 3-16','Looper','Pitch']
rows = re.findall(r'^FX (\d+) x (\d+) y (\d+) peak (\d+) tail (\d+)$',
                  (ev/'fx-app.log').read_text(),re.M)
assert len(rows) == len(programs)
pcm = np.fromfile(host/'fx.pcm',dtype='<i2').reshape(len(rows),384*256)
assert len({x.tobytes() for x in pcm}) == len(rows)
assert np.abs(pcm.astype(float)).max() < 20480
with (ev/'FX-tour.csv').open('w',newline='') as f:
    writer=csv.writer(f)
    writer.writerow(['program','name','start_seconds','K2','K3','peak','late_peak','last_4096_peak','mean_pcm'])
    for i,(name,clip,row) in enumerate(zip(programs,pcm,rows)):
        j,x,y,peak,late=map(int,row)
        assert j==i and np.abs(clip).max()==peak
        assert np.abs(clip[191*256:335*256]).max()==late
        assert np.abs(clip[-4096:]).max()<=1
        writer.writerow([i,name,round(i*len(clip)/44100,4),x,y,peak,late,np.abs(clip[-4096:]).max(),round(clip.mean(),4)])
with wave.open(str(ev/'FX-tour.wav'),'wb') as w:
    w.setparams((1,2,44100,0,'NONE',''))
    w.writeframes(pcm.tobytes())
print('PASS',pcm.size,'integrated Classic frames, 17 distinct takes, unscaled peak',np.abs(pcm).max())
