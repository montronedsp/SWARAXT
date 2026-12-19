# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Direct matched-time comparison. No correlation search, gain fitting or phase alignment."""
from pathlib import Path
import numpy as np
from scipy.io.wavfile import write
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import csv,os

rate=20000000/510
ev=Path(os.environ['FM_EVIDENCE'])
x=np.memmap('measurements.bin',dtype='<f4',mode='r')
music=x[:1966080].reshape(16,-1,3)
probes=x[1966080:3538944].reshape(8,-1,3)
ring=x[3538944:].reshape(3,28,48000,2)
assert np.isfinite(x).all()
old=np.memmap(Path(os.environ["FM_ROOT"])/'out/f03b/measurements.bin',dtype='<f4',mode='r')
previous=old[:3538944].reshape(-1,3)
assert old.size==x.size
assert np.array_equal(previous[:,::2],x[:3538944].reshape(-1,3)[:,::2])
assert np.array_equal(old[3538944::2],x[3538944::2])
print('PASS unchanged desktop oracle columns for all cases')
baseline=old[:1966080].reshape(16,-1,3)
def rms(a):return np.sqrt(np.mean(np.square(a.astype(float))))
def db(a):return 20*np.log10(max(1e-14,a))
def relative(a,b):return db(rms(b-a)/rms(a))
def frequency(y):
    f=np.flatnonzero((y[1:]>=0)&(y[:-1]<0))
    assert len(f)>3
    crossings=f-y[f]/(y[f+1]-y[f])
    return rate*(len(f)-1)/(crossings[-1]-crossings[0])
def listen(y):
    t=np.arange(int(len(y)*44100/rate))*rate/44100
    return np.column_stack([np.interp(t,np.arange(len(y)),c) for c in y.T[:2]])
def audio(name,tracks):
    result=np.vstack([np.vstack([listen(t),np.zeros((4410,2))]) for t in tracks])
    assert np.max(np.abs(result))<2
    write(ev/name,44100,np.rint(result*12288).astype('<i2'))
labels=['Saw','Square','Triangle','CZ Resonant','Quad Saw','FM','WT4','User ROM','Crushed','Filtered noise',
        'Vowel','Sum','Sync','Ring','Bits','SEQ']
probe_names=['−18 dB','−12 dB','−6 dB','0 dB','DC','Impulse','CV changes','Extreme resonance and release']
rows=[]
with (ev/'classic-errors.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['case','fixed_vs_eco_relative_dB','normal_vs_eco_relative_dB','fixed_peak','max_abs_error','mean_last_10000'])
    for name,y in zip(labels+probe_names,list(music)+list(probes)):
        a,b,c=y.T
        row=[name,relative(a,b),relative(a,c),float(np.max(abs(b))),float(np.max(abs(b-a))),float(b[-10000:].mean())]
        rows.append(row)
        w.writerow(row)
assert max(v[1] for v in rows[:16])<=-55
assert max(abs(v[5]) for v in rows)<0.01
assert np.argmax(abs(probes[5,:,0]))==np.argmax(abs(probes[5,:,1]))
assert np.max(abs(probes[7,-10000:,1]))<0.01
print('Musical cases worst relative RMS dB',max(v[1] for v in rows[:16]))
print('Drive sweep relative RMS dB',[round(v[1],3) for v in rows[16:20]])
print('DC input last-window mean',rows[20][-1],'impulse peak index',np.argmax(abs(probes[5,:,1])))
print('Impulse, CV changes and extreme transition relative RMS dB',[round(v[1],3) for v in rows[-3:]])
print('Normal vs Eco musical range dB',min(v[2] for v in rows[:16]),max(v[2] for v in rows[:16]))
print('Peak board output',np.max(abs(x)))
amp=np.empty((3,28,2))
worst_cents=worst_db=0
with (ev/'resonance.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['cutoff_cv','res_code','eco_rms','fixed_rms','eco_hz','fixed_hz','cents','dB'])
    for i,cutoff in enumerate([96,160,216]):
        for j,y in enumerate(ring[i]):
            a,b=y[-10000:].T
            u,v=rms(a),rms(b)
            amp[i,j]=[u,v]
            assert (u>.001)==(v>.001)
            stats=[]
            if u>.01:
                fa,fb=frequency(a),frequency(b)
                cents=1200*np.log2(fb/fa)
                err=db(v/u)
                worst_cents=max(worst_cents,abs(cents))
                worst_db=max(worst_db,abs(err))
                stats=[fa,fb,cents,err]
            w.writerow([cutoff,36+j,u,v,*stats])
        print('Cutoff',cutoff,'first code with final RMS above .001, Eco and fixed',36+np.argmax(amp[i]>.001,axis=0))
assert worst_cents<5 and worst_db<.5
print('Worst sustained error cents and dB',worst_cents,worst_db)
print('Musical cases worst relative RMS candidate vs B, dB',max(relative(b[:,1],c[:,1]) for b,c in zip(baseline,music)))
audio('Classic-AB.wav',music)
audio('Full-vs-Compact.wav',[np.column_stack((b[:,1],c[:,1])) for b,c in zip(baseline,music)])
audio('Resonance-AB.wav',ring[:,24])
prior=np.memmap(Path(os.environ["FM_ROOT"])/'out/f03c/measurements.bin',dtype='<f4',mode='r')
cmusic=prior[:1966080].reshape(16,-1,3)
assert np.array_equal(prior[:3538944].reshape(-1,3)[:,::2],x[:3538944].reshape(-1,3)[:,::2])
assert np.array_equal(prior[3538944::2],x[3538944::2])
print('Musical cases worst relative RMS D vs C, dB',max(relative(b[:,1],c[:,1]) for b,c in zip(cmusic,music)))
audio('C-vs-D.wav',[np.column_stack((b[:,1],c[:,1])) for b,c in zip(cmusic,music)])
c,d=[np.fromfile('build/host/n53-'+kind+'.pcm',dtype='<i2').astype(float) for kind in ('c','d')]
assert len(c)==len(d)==98304
print('N53 vs C, relative dB and peak PCM delta',relative(c,d),np.max(abs(c-d)))
assert relative(c,d)<-55
write(ev/'Note-53.wav',44100,np.column_stack((c,d)).astype('<i2'))
upper=np.fromfile('upper.bin',dtype='<f4').reshape(9,6,48000,2)
assert np.isfinite(upper).all() and np.max(np.abs(upper))<3.99
driven=[]; sustained=[]
with (ev/'upper.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['cutoff','res_code','driven_relative_dB','eco_tail_rms','trial_tail_rms','tail_cents','tail_dB'])
    for i,cutoff in enumerate([200,216,222,223,224,230,240,250,255]):
        for j,r in enumerate([9,24,25,40,52,63]):
            a,b=upper[i,j].T
            delta=relative(a[:8192],b[:8192])
            u,v=rms(a[-10000:]),rms(b[-10000:])
            assert (u>.001)==(v>.001)
            stats=[]
            if r<=40:driven.append(delta)
            if u>.01:
                stats=[1200*np.log2(frequency(b[-10000:])/frequency(a[-10000:])),db(v/u)]
                sustained.append(stats)
            w.writerow([cutoff,r,delta,u,v,*stats])
print('Upper 54 cases, non-oscillating drive worst relative dB',max(driven),
      'sustained count, worst cents and dB',len(sustained),np.max(np.abs(sustained),axis=0))
assert max(driven)<-55 and np.all(np.max(np.abs(sustained),axis=0)<[5,.5])
a,b=probes[7,30000:48000,:2].T
cents=1200*np.log2(frequency(b)/frequency(a))
level=db(rms(b)/rms(a))
print('Extreme cutoff, resonance 63 driven tone cents and level dB',cents,level)
assert abs(cents)<5 and abs(level)<.5
fig,axes=plt.subplots(2,2,layout='constrained',figsize=(11,6.6))
fig.suptitle('SWARA FM   /   Classic filter and VCA     ·     F03-D',weight='bold',size=16)
for j,color,style,lw,label in [(0,'#ce7700','-',3,'SWARA Eco'),(1,'#163445','--',1.25,'FM-1 fixed')]:
    a=music[0,15360:15920,j]
    axes[0,0].plot(np.arange(len(a))/rate*1e3,a,style,color=color,lw=lw,label=label)
    spec=abs(np.fft.rfft(probes[5,:,j]))
    axes[0,1].semilogx(np.fft.rfftfreq(65536,1/rate)[1:],20*np.log10(np.maximum(spec[1:],1.e-6)),style,color=color,lw=lw)
    axes[1,0].plot(np.arange(36,64),amp[1,:,j],style,color=color,lw=lw)
axes[0,0].set(title='Saw  /  same native time',xlabel='Time (ms)',ylabel='Output')
axes[0,0].legend(fontsize=8,loc='lower right')
axes[0,1].set(title='Impulse response with VCA opening',ylabel='Magnitude (dB)',xlabel='Frequency (Hz)',ylim=(-90,1),xlim=(20,19500))
axes[1,0].set(title='Free oscillation  /  cutoff byte 160',xlabel='Resonance code',ylabel='Final RMS')
axes[1,1].bar(np.arange(16),[-r[1] for r in rows[:16]],color='#1d7964')
axes[1,1].axhline(55,color='#b45714',ls='--',label='55 dB criterion')
axes[1,1].legend(fontsize=8,loc='lower left')
axes[1,1].set(title='Signal to error ratio',xlabel='Musical case index',ylabel='dB',xticks=range(16))
for ax in axes.flat:
    ax.spines[['top','right']].set_visible(False)
    ax.grid(alpha=.14)
fig.savefig(ev/'Classic.png',dpi=123)
