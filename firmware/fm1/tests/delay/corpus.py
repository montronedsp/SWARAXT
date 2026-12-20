# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from probe import *
from scipy import signal as sig
import json,csv
new=load('dly')
ref=ct.CDLL(str(work/'ref.so'))
ref.reference.restype=None
ref.reference.argtypes=[ct.c_void_p]*2+[ct.c_int]+[ct.c_double]*3+[ct.c_int]
def wetref(s,p,x,y,bpm):
    a=np.asarray(s,np.float64,order='C')
    out=np.empty_like(a)
    delay,_,feedback,_=params(p,x,bpm)
    ref.reference(a.ctypes.data,out.ctypes.data,len(s),delay,feedback,y/256,int(p==8))
    return out
def recon(a):
    t=262144.
    a=sig.lfilter([1,157041/t,18555/t],[1,-144776/t,83564/t],a)
    return sig.lfilter([1,78195/t,-15903/t],[1,342339/t,164805/t],a)*(285321/t)
def dc(a):
    return np.clip(sig.lfilter([1,-1],[1,-1+1673/(1<<24)],np.clip(a,-81920,81920)),-81920,81920)
def series(s,p=6,x=254,y=252,bpm=120):
    for name,obj in [('91430',base),('91431',new)]:
        out=render(obj,s,p,x,y,bpm)
        yield name, [out[:,0].astype(float),out[:,1]/32,out[:,2]*4.,out[:,3]*4.]
    wet=wetref(s,p,x,y,bpm)
    a=recon(s+wet)
    yield 'double',[wet,recon(wet),dc(a)-dc(recon(s)),dc(a)]
def write(name,rows):
    with open(ev/(name+'.csv'),'w') as f:
        c=csv.DictWriter(f,fieldnames=rows[0]);c.writeheader();c.writerows(rows)
def data(id,seconds=2.75,peak=6600):
    a=np.fromfile(work/('p%d-live.pcm'%id),np.int16).astype(float)[:int(fs*seconds)]
    a[-441:]*=np.linspace(1,0,441)
    return np.rint(a*(peak/max(abs(a)))).astype(np.int16)
def tail(s,n=3):
    return np.pad(s,(0,int(fs*n)))
def ser(a,b):
    return float(db(rms(b)/max(1e-12,rms(a-b))))
def band(y,f):
    return level(y,f)
