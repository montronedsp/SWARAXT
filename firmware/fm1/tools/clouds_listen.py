# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Actual 44.1 kHz app renders from the panel's own program data."""
from pathlib import Path
import numpy as np
from scipy.io import wavfile
from PIL import Image
import sys,json
work=Path(sys.argv[1])
folder=work/'listen'
folder.mkdir(exist_ok=True)
report={}
for key,name in [(10,'Resonant Bass'),(3,'Wavetable Tone'),(5,'FM Bell'),(4,'CZ Metallic'),(6,'Vowel Formant'),(9,'Sequenced Motion')]:
    tracks=[]
    for wet in (0,1):
        x=np.fromfile(work/f'demo-{key}-{wet}.pcm','<i2').reshape(-1,2)
        assert len(x)==2240*256
        assert np.any(x[:,0]!=x[:,1])==bool(wet)
        label=name+(' - Clouds' if wet else ' - Dry')
        wavfile.write(folder/(label+'.wav'),44100,x)
        report[label]=dict(peak=int(np.max(np.abs(x.astype(int)))),mean=x.mean(0).tolist(),
            rms=np.sqrt((x.astype(float)**2).mean(0)).tolist(),correlation=float(np.corrcoef(x.T)[0,1]),
            tail_peak_100ms=int(np.max(abs(x[-4410:]))))
        tracks.append(x)
    assert np.array_equal(tracks[0][:1024],tracks[1][:1024])
    assert np.any(tracks[1][44100*4:]!=tracks[0][44100*4:])
    print('PASS 44.1k stereo dry/wet',name,report[label])
(work/'logs/demos.json').write_text(json.dumps(report,indent=2)+'\n')
for ms in [240,400,600,1020,1700,2350]:
    x=Image.open(work/f'panel-{ms}.ppm')
    x.resize((720,720),Image.Resampling.NEAREST).save(work/f'panel-{ms}.png')
