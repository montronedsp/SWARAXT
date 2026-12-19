# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Report the driven phase and spectrum separately from free oscillation."""
from pathlib import Path
import csv,os
import numpy as np
from scipy.io.wavfile import write
ev=Path(os.environ['FM_EVIDENCE'])
load=lambda name: np.fromfile(name,dtype='<f4').reshape(9,6,48000,2)
c,d=load('upper-c.bin'),load('upper.bin')
assert np.array_equal(c[:,:,:,0],d[:,:,:,0])
db=lambda x: 20*np.log10(max(1.e-14,x))
norm=np.linalg.norm
tracks=[]
levels=[]
deltas=[]
with (ev/'strong-feedback.csv').open('w',newline='') as stream:
    writer=csv.writer(stream)
    writer.writerow(['cutoff','res_code','C_minus_Eco_rel_dB','D_minus_Eco_rel_dB','D_minus_C_rel_dB',
                     'D_vs_Eco_level_dB','Eco_peak_bin','C_peak_bin','D_peak_bin','D_vs_Eco_magnitude_rel_dB'])
    for i,cutoff in enumerate([200,216,222,223,224,230,240,250,255]):
        for j,r in enumerate([52,63],4):
            a,b,e=[data[i,j,:8192,k].astype(float) for data,k in ((c,0),(c,1),(d,1))]
            ma,mb,me=[abs(np.fft.rfft(v*np.hanning(len(v)))) for v in (a,b,e)]
            delta=db(norm(e-a)/norm(a))
            level=db(norm(e)/norm(a))
            writer.writerow([cutoff,r,db(norm(b-a)/norm(a)),delta,db(norm(e-b)/norm(b)),
                             level,ma.argmax(),mb.argmax(),me.argmax(),db(norm(me-ma)/norm(ma))])
            levels.append(level)
            deltas.append(delta)
            # Same time grid, fixed common gain. Retain the onset and
            # 200 ms of tail. Resample only for the listening copy.
            t=np.arange(18000*44100*510//20000000)*20000000/(510*44100)
            tracks.append(np.column_stack([np.interp(t,np.arange(18000),v[i,j,:18000,1])
                                           for v in (c,d)]))
            tracks.append(np.zeros((4410,2)))
pcm=np.rint(np.vstack(tracks)*6144)
assert np.max(abs(pcm))<32767
write(ev/'Strong-feedback-C-vs-D.wav',44100,pcm.astype('<i2'))
print('18 self-oscillating driven probes, D vs Eco worst absolute RMS level difference dB',max(map(abs,levels)))
print('D vs Eco relative waveform error range dB',min(deltas),max(deltas))
print('These are phase-sensitive driven differences. See strong-feedback.csv and audition separately.')
