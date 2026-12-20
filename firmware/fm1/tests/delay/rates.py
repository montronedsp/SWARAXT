# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from corpus import *
import math
def reduced(s,m):
    # Plain Delay. Offline acausal compensation for both FIR group delays.
    filt=sig.firwin(96*m+1,0.94/m,window=('kaiser',10))
    a=np.clip(np.rint(sig.resample_poly(s.astype(float),1,m,window=filt)),-32768,32767)
    d=params(6,254,120)[0]/m
    j=np.arange(-32,33);h=np.sinc(j-(d-int(d)))*np.blackman(65);h/=sum(h)
    w=sig.fftconvolve(a,h)[32:32+len(a)]
    w=np.pad(w,(int(d),0))[:len(a)]*252/256
    return sig.resample_poly(w,m,1,window=filt)[:len(s)]
if __name__=='__main__':
    rows=[]
    for m in (1,2,3,4,5):
        rate=fs/m
        for f in (997,4000,8000,12000,16000,19000):
            s=tone(f,4)
            wet=render(new,s,6,254)[:,0] if m==1 else reduced(s,m)
            y=wet[-2*fs:]
            fold=abs(f-round(f/rate)*rate)
            rows.append(dict(rate=rate,hz=f,ring_bytes=2*(49664 if m==1 else math.ceil(params(14,255,40)[0]/m)+3),
                         cutoff=0 if m==1 else rate*.47,taps_each=0 if m==1 else 96*m+1,
                         causal_pair_ms=0 if m==1 else (96*m/fs*1000),gain_db=db(band(y,f)/8192),
                         fold_Hz=fold if fold!=f else None,fold_db=db(band(y,fold)/8192) if fold!=f else None))
    write('rates',rows)
    for r in rows[::6]:
        print(r['rate'],r['ring_bytes'],'B, 997..19k gains dB',*[round(float(t['gain_db']),2) for t in rows if t['rate']==r['rate']])
