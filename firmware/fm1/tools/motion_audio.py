# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Raw FM-1 host output, identical note and knob settings, routes off then on."""
from pathlib import Path
import csv
import numpy as np
import sys
import wave

base=Path(sys.argv[2])
pcm=np.fromfile(sys.argv[1],dtype='<i2').reshape(2,2,690*256)
def save(name,data):
    with wave.open(str(base/(name+'.wav')),'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(44100)
        f.writeframes(data.astype('<i2').tobytes())

with (base/'audio.csv').open('w',newline='') as csvfile:
    rows=csv.writer(csvfile)
    rows.writerow(['board','patch','frames','peak','rms','mean','last_20ms_peak','active_spectral_centroid_hz'])
    for name,pair in zip(['Dry','Classic'],pcm):
        for label,signal in zip(['Base','Motion'],pair):
            x=signal.astype(float)
            assert not x[:2048].any() and 300<abs(x).max()<29491
            for n in [8,173,338,503]:
                assert abs(x[(n+10)*256:(n+100)*256]).max()>300
            frames=x.reshape(-1,512)
            power=abs(np.fft.rfft(frames*np.hanning(512),axis=1))**2
            center=(power*np.fft.rfftfreq(512,1/44100)).sum()/power.sum()
            record=[name,label,x.size,int(abs(x).max()),round(np.sqrt(np.mean(x*x)),2),
                    round(x.mean(),3),int(abs(x[-882:]).max()),round(center,2)]
            print(*record)
            rows.writerow(record)
            save(name+'-'+label,signal)
        assert np.count_nonzero(pair[0]!=pair[1])>44100
        save(name+'-AB',np.concatenate((pair[0],np.zeros(11025,dtype='<i2'),pair[1])))
