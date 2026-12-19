# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Compare independently rendered mixed bytes, spectra and output at the board rate."""
import csv
import json
import os
from pathlib import Path
import re
import numpy as np
from scipy.io.wavfile import write
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

ev = Path(os.environ["FM_EVIDENCE"])
panel = (Path(__file__).resolve().parents[1]/'device/dual_panel.h').read_text()
rate = 20_000_000/510
rows = np.fromfile('compare.bin', 'u1').reshape(60,1024,81)
n = 40960
length = (n*22491+19999)//20000
device = np.fromfile('dual.pcm','<i2').reshape(60,length)
ticks = np.arange(1,length+1)*20000
i,rem = divmod(ticks,22491)
frac = rem*32768//22491
window = np.hanning(5120)
gap = 4410
def trunc(x,y):
    return np.sign(x)*(np.abs(x)//y)
def adapter(byte,gain):
    # Independent integer history and closed-form output times.
    acc = 0
    wet = []
    for x in byte.tolist():
        high = x*64-int(acc/1024)
        acc += high
        wet.append(high)
    z = np.r_[0,0,trunc(np.array(wet)*gain,256)]
    return z[i]+trunc((z[i+1]-z[i])*frac,32768)
def labels(key):
    return re.findall('"([^"]+)"',panel.split(' '+key+'[]={',1)[1].split('};',1)[0])
def spectrum(x):
    return np.fft.rfft(x.reshape(8,5120)*window)
def compare():
    with (ev/'comparisons.csv').open('w',newline='') as file:
        w=csv.writer(file)
        w.writerow(['case','track','start_s','code','name','native_peak_error','complex_fft_max_error',
                    'raw_mean_byte','raw_min_byte','raw_max_byte','output_peak','pcm_error'])
        case=0
        for group,key,count in [('oscillators','waves',35),('operators','op_title',14),('sub','subs',11)]:
            names=labels(key)
            assert len(names)==count
            track=[]
            for code,name in enumerate(names):
                row=rows[case].astype(np.int64)
                a=row[:,1:41].ravel()-128
                b=row[:,41:].ravel()-128
                err=np.max(abs(a-b))
                delta=np.max(abs(spectrum(a)-spectrum(b)))
                y=adapter(a,np.repeat(row[:,0],40))
                actual=device[case].astype(np.int64)
                peak=np.max(abs(actual))
                pcm_error=np.max(abs(y-actual))
                assert err==0 and delta==0 and pcm_error==0 and peak<29491
                if case:assert peak>0
                w.writerow([case,group,round(code*(length+gap)/44100,5),code,name,err,delta,
                            a.mean(),a.min()+128,a.max()+128,peak,pcm_error])
                track.extend([np.column_stack((y,actual)).astype('<i2'),np.zeros((gap,2),'<i2')])
                case+=1
            write(ev/(group+'.wav'),44100,np.vstack(track))
    print('PASS 60 stereo pairs, 2457600 native mixed bytes, 480 Hann spectra and',device.size,
          '44.1 kHz PCM frames identical. Left = adapted SWARA, right = F02 host.')
compare()
stats=np.genfromtxt(ev/'host-timing.csv',delimiter=',',names=True)
assert np.array_equal(stats['case'],np.arange(60))
report={'max_peak_pcm':int(stats['peak_pcm'].max()),'max_abs_settled_dc_fs':float(np.max(abs(stats['settled_dc_fs']))),
        'host_highest_p99_us':float(stats['host_p99_ns'].max()/1000),
        'host_max_us':float(stats['host_max_ns'].max()/1000),
        'host_worst_p99_case':int(np.argmax(stats['host_p99_ns']))}
print(json.dumps(report))
(ev/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
fig,axes=plt.subplots(4,2,figsize=(11,8),layout='constrained')
fig.suptitle("SWARA FM   /   F02     ·     Native mixer comparison",weight='bold',size=16)
for ax,(case,name) in zip(axes,[(10,'Linear FM'),(24,'Vowel'),(36,'Hard sync'),(37,'Ring mod')]):
    for k,color,style,line,label in [(1,'#da8505','-',3,'SWARA XT'),(41,'#152e37','--',1.2,'F02')]:
        x=rows[case,:,k:k+40].astype(float).ravel()-128
        ax[0].plot(np.arange(320)/rate*1000,x[3*5120+800:3*5120+1120]/128,style,color=color,lw=line,label=label)
        amp=abs(spectrum(x)[3])/(64*window.sum())
        ax[1].plot(np.fft.rfftfreq(5120,1/rate)/1000,20*np.log10(np.maximum(amp,1e-6)),style,color=color,lw=line)
    ax[0].set(ylabel=name,ylim=(-1.05,1.05),xlim=(0,8))
    ax[1].set(ylim=(-85,4),xlim=(0,19.61))
    for a in ax:
        a.grid(alpha=.15)
        a.spines[['top','right']].set_visible(False)
axes[0,0].set_title('Waveform  ·  8 ms detail')
axes[0,1].set_title('Spectrum  ·  5,120 samples, Hann')
axes[0,0].legend(ncol=2,loc='upper right',fontsize=8)
axes[-1,0].set_xlabel('Time (ms)')
axes[-1,1].set_xlabel('Frequency (kHz)   /   Level (dBFS)')
fig.savefig(ev/'comparison.png',dpi=130)
