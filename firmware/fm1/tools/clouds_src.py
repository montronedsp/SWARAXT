# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Exact rational phase banks. DC normalized per phase after Q14 rounding."""
from pathlib import Path
import numpy as np
import sys
def bank(rate,count,n,hz,beta):
    # History walks newest first. 0 <= sub-frame delay < 1.
    t=np.arange(n)-(n//2-1)-np.arange(count)[:,None]/count
    w=np.i0(beta*np.sqrt(np.maximum(0,1-(2*t/n)**2)))/np.i0(beta)
    h=np.sinc(2*hz/rate*t)*w
    q=np.rint(16384*h/h.sum(1)[:,None]).astype(int)
    q[np.arange(count),np.argmax(q,axis=1)]+=16384-q.sum(1)
    assert np.abs(q).max()<32768 and np.all(q.sum(1)==16384)
    return q
def measure(rate,q):
    f=np.fft.rfftfreq(4096,1/rate)
    y=20*np.log10(abs(np.fft.rfft(q/16384,4096,axis=1))+1e-14)
    print(rate,q.shape,'L1',abs(q).sum(1).max(),'passband 0-10k dB',y[:,f<=10000].min(),y[:,f<=10000].max(),
        'stopband dB',y[:,f>=min(rate/2,16000)].max(),'at 12k',y[:,np.argmin(abs(f-12000))].min())
with Path(sys.argv[1]).open('w') as f:
    print('// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later',file=f)
    for label,rate,count,n in [('down',44100,320,24),('up',32000,441,18)]:
        for size in [n-6,n]:
            q=bank(rate,count,size,13000,5.25)
            measure(rate,q)
        assert abs(q).sum(1).max()<34000
        print('static const int16_t cloud_%s[%d][%d]={'%(label,count,n),file=f)
        for row in q:print('{'+','.join(map(str,row))+'},',file=f)
        print('};',file=f)
