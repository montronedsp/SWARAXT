# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Isolate historical rate conversion, and the 1 kHz delay-read staircase."""
import json,re,sys,subprocess
from pathlib import Path
import numpy as np
work=Path(sys.argv[1])
h=(work/'cloud_src.h').read_text()
q=np.array([int(t) for line in h.splitlines() if line.startswith('{') for t in re.findall(r'-?\d+',line)],np.int32)
down,up=q[:24*320].reshape(320,24),q[24*320:].reshape(441,18)
def db(v):return float(20*np.log10(max(1.e-14,float(v))))
def rms(v):return np.sqrt(np.mean(v**2))
def dot(data,p,phase,coef):
    rows=np.lib.stride_tricks.sliding_window_view(np.pad(data,(coef.shape[1],0)),coef.shape[1])[:,::-1]
    return np.einsum('ij,ij->i',rows[p+1],coef[phase],dtype=np.int64)
# One second for integer-bin FFT after priming both exact rational banks.
clock=(np.arange(88200)+1)*320
wi=clock//441-1
k=np.arange(1,wi[-1]+2)*441
n=(k-1)//320
report={}
for hz in [997,8000,10000,12000,15000,17000,20000]:
    x=np.rint(16000*np.sin(2*np.pi*hz*np.arange(88200)/44100)).astype(np.int32)
    # Q15 -> Q21 mono -> Q14 history -> Q15, with no tank between.
    send=(dot(x,n,clock[n]-k,down)+64)//128
    hist=(send+128)//256
    phase=clock%441
    report[hz]={}
    for engine,pos,frac in [('r1',wi,phase),('corrected',wi-(phase==0),(-phase)%441)]:
        expected=(dot(hist,pos,frac,up)+4096)//8192
        raw=subprocess.run([work/('unity-'+engine)],input=x.astype('<i2').tobytes(),stdout=subprocess.PIPE,check=True)
        y=np.frombuffer(raw.stdout,'<i4')
        assert np.array_equal(expected,y)
        z=abs(np.fft.rfft(y[-44100:]))*2/(44100*16000)
        direct=db(z[hz]);z[hz]=0
        report[hz][engine]=dict(direct_db=direct,spur_db=db(z.max()),spur_hz=int(z.argmax()))
        print(engine,'unity loop',hz,'Hz direct',round(direct,2),'dB, largest other component',round(db(z.max()),2),'dB at',z.argmax(),'Hz')
        if engine=='corrected' and hz<=10000:assert abs(direct)<.1 and db(z.max())< -60
assert report[8000]['r1']['spur_db']> -5 and report[8000]['r1']['spur_hz']==20100
# Controlled 8 kHz complex tone and the 100-sample modulation excursion.
# Continuous fractional read isolates control stepping from audio interpolation.
# Evaluate at the same 44.1 kHz observation grid for a direct comparison.
t=np.arange(441000)/44100
freq=np.arccos(1-25/2**24)*1000/(2*np.pi)
def lfo(t):return 50*(1+np.cos(2*np.pi*freq*t))
def read(delay):return np.exp(-2j*np.pi*8000*delay/32000)
ref=read(lfo(t))
u=np.floor(t*1000)/1000
held=read(lfo(u))
linear=read(lfo(u)+(lfo(u+.001)-lfo(u))*(t-u)*1000)
res={}
for name,v in [('held',held),('linear',linear)]:
    error=v-ref
    f=np.fft.fftfreq(len(t),1/44100)
    band=np.abs(np.abs(f)-1000)<150
    e=db(np.linalg.norm(np.fft.fft(error)[band])/len(t))
    res[name]=dict(error_db=db(rms(abs(error))),sideband_db=e)
    print('Isolated control hold',name,'850-1150 Hz offset band dBc',round(e,2))
assert res['linear']['sideband_db']<res['held']['sideband_db']-30
(work/'logs/rate-probe.json').write_text(json.dumps(dict(unity=report,modulation=res),indent=2)+'\n')
