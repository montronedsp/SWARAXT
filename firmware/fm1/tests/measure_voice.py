# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the C path to immutable F01-B captures, without an alignment search."""
from pathlib import Path
import csv
import json
import os
import numpy as np
from scipy.io.wavfile import write
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

root = Path(os.environ["FM_ROOT"])
captures = root/'out/captures'
ev = Path(os.environ['FM_EVIDENCE'])
rate = 20_000_000/510
notes = [36,57,69,84]
out = np.fromfile("output.pcm","<i2").reshape(4,-1)
report = {}
def quant(x, divisor):
    return int(x/divisor) # independent float evaluation with truncation toward zero

for i,n in enumerate(notes):
    a = np.fromfile(f"raw-{n}.bin",np.uint8).reshape(1600,41)
    raw = a[:,1:].flatten().astype(float)-128
    name = f"original-1-{n}"
    swara = 128*np.fromfile(captures/(name+".f32"),"<f4").astype(float)
    trace = np.loadtxt(captures/(name+".csv"),delimiter=',',skiprows=1,usecols=(4,))
    assert np.array_equal(swara,raw) and np.array_equal(trace,a[:,0])
    diff = raw-swara
    spectrum = lambda x: np.fft.rfft(x[8000:8000+32768]*np.hanning(32768))
    assert np.array_equal(spectrum(raw),spectrum(swara))
    # Independently apply the DC and VCA adapter to saved SWARA bytes, then
    # interpolate on a double-precision timeline offset by one native sample.
    mean = 0
    dry = [0,0]
    for j,x in enumerate(swara):
        high = x*64-quant(mean,1024)
        mean += high
        dry.append(quant(high*trace[j//40],256))
    t = np.arange(1,out.shape[1]+1)*rate/44100.
    target = np.interp(t,np.arange(len(dry)),dry)
    err = out[i].astype(float)-target
    assert np.abs(err).max()<=2 and not out[i,-4400:].any()
    hd = 128*np.fromfile(captures/f"hd-1-{n}.f32","<f4").astype(float)
    report[n] = dict(native_max_abs=float(np.max(abs(diff))),native_mismatches=int(np.count_nonzero(diff)),
                     native_fft_delta=float(np.max(abs(spectrum(raw)-spectrum(swara)))),
                     vca_mismatches=int(np.count_nonzero(a[:,0]-trace)),
                     hd_raw_delta_rms_FS=float(np.sqrt(np.mean(((hd-raw)/128)**2))),
                     final_peak=int(np.max(abs(out[i]))),pcm_max_error=float(np.max(abs(err))))
    if n==69:
        plot=(raw,swara,hd,diff,err)
write(ev/"SWARA-FM-F01-D-four-notes.wav",44100,out.ravel())

# Estimate actual rendered pitch from the phase advance between two Hann
# windows one second apart. Demodulate close to the exact table frequency
# to keep the residual inside +/-0.5 Hz even in the top octave.
pitch=np.fromfile("pitch.pcm","<i2").reshape(127,2,44100)
steps=np.loadtxt('steps.csv',delimiter=',')
times=np.arange(44100)/44100.
est=[]
with (ev/'pitch.csv').open('w') as f:
    writer=csv.writer(f)
    writer.writerow(['midi','table_hz','render_hz','render_cents'])
    for n in range(1,128):
        hz=steps[n,1]
        h=np.hanning(44100)*np.exp(-2j*np.pi*hz*times)
        z=np.sum(pitch[n-1]*h,axis=1)
        assert np.min(np.abs(z))>100000
        measured=hz+np.angle(z[1]*np.conj(z[0])*np.exp(-2j*np.pi*hz))/(2*np.pi)
        cents=1200*np.log2(measured/440.)-(n-69)*100
        est.append(cents)
        writer.writerow([n,hz,measured,cents])
print("Measured MIDI 1..127 worst cents",max(map(abs,est)),"panel 29..103",max(map(abs,est[28:103])))
print(json.dumps(report,indent=2))
assert max(map(abs,est))<1
(ev/'capture-comparison.json').write_text(json.dumps(report,indent=2)+'\n')
raw,swara,hd,diff,err=plot
fig,axes=plt.subplots(4,1,figsize=(10,9),layout='constrained')
fig.suptitle("SWARA FM   /   F01-D     ·     A4, timbre 0, velocity 100",weight='bold',size=15)
x=1000*np.arange(320)/rate
axes[0].plot(x,swara[8000:8320]/128,color='#bd6600',lw=3,label='SWARA original')
axes[0].plot(x,raw[8000:8320]/128,'--',color='#182d36',label='F01-D')
axes[0].set(xlabel='Native time (ms)',ylabel='Raw / FS')
axes[0].legend(loc='upper right',ncol=2)
freq=np.fft.rfftfreq(32768,1/rate)
for y,col,label in [(hd,'#92a2a3','HD comparison'),(swara,'#bd6600','Original'),(raw,'#182d36','F01-D')]:
    axes[1].plot(freq/1000,20*np.log10(np.maximum(abs(spectrum(y))/1048576,1e-8)),color=col,
                 lw=1.6 if label=='Original' else .8,ls='--' if label=='F01-D' else '-',label=label)
axes[1].set(xlabel='Native spectrum (kHz)',ylabel='dBFS',ylim=(-85,4),xlim=(0,19.61))
axes[1].legend(ncol=3,loc='upper right')
axes[2].plot(np.arange(len(diff))/rate,diff,color='#126354')
axes[2].set(xlabel='Time (s)',ylabel='Native byte error',ylim=(-1.1,1.1))
axes[3].plot(np.arange(len(err))/44100,err,color='#126354',lw=.3)
axes[3].set(xlabel='Time (s)   ·   44.1 kHz adapter vs double-precision interpolation',ylabel='PCM error',ylim=(-2,2))
for ax in axes:
    ax.spines[['top','right']].set_visible(False)
    ax.grid(alpha=.16)
fig.savefig(ev/'comparison.png',dpi=135)
