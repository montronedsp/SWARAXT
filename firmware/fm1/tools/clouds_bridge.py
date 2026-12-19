# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Corrected host-only 32 kHz comparison with the untouched Clouds renderer."""
import json,re,subprocess,sys
from pathlib import Path
import numpy as np
from scipy.io import wavfile

d=Path(sys.argv[1])
h=Path(sys.argv[2]).read_text()
q=np.array([int(t) for line in h.splitlines() if line.startswith('{') for t in re.findall(r'-?\d+',line)],np.int32)
down,up=q[:24*320].reshape(320,24),q[24*320:].reshape(441,18)
def dot(data,indices,phases,coef):
    n=coef.shape[1]
    src=np.lib.stride_tricks.sliding_window_view(np.pad(data,(n,0)),n)[:,::-1]
    out=np.empty(indices.shape,dtype=np.int64)
    for i in range(0,len(indices),8192):
        j=slice(i,i+8192)
        out[j]=np.einsum('ij,ij->i',src[indices[j]+1],coef[phases[j]],dtype=np.int64)
    return out
def render(x,orig):
    clock=(np.arange(len(x))+1)*320
    wi=clock//441-1
    k=np.arange(1,wi[-1]+2)*441
    n=(k-1)//320
    send=(dot(x,n,clock[n]-k,down)+64)//128
    p=np.zeros(((len(send)+31)//32,67),'<f4')
    p[:,0]=108/127
    p[:,1]=1-67/127
    p[:,2]=84/127
    if not orig:
        p[:,0]=((11469+(20644*108+63)//127)/32768-.35)/.63
        p[:,1]=((31785-(12124*67+63)//127)/32768-.6)/.37
    p[:,3:]=np.pad(np.repeat(send/4194304,2),(0,len(p)*64-len(send)*2)).reshape(-1,64)
    raw=subprocess.run([d/('original-render' if orig else 'core-fast'),'1'],input=p.tobytes(),stdout=subprocess.PIPE,check=True).stdout
    wet=np.frombuffer(raw,'<f4').reshape(-1,2).astype(float)
    hist=np.clip(np.floor(wet*16384+.5),-61440,61440).astype(int)
    # Center every kernel on the requested continuous timestamp minus
    # nine tank frames. Derive integer index and fractional delay from
    # that time, independently of the circular buffer implementation.
    target=clock-10*441
    index=(target+440)//441+8
    phase=(index-8)*441-target
    ret=np.column_stack([(dot(w,index,phase,up)+4096)//8192 for w in hist.T])
    # Only the completed stereo return is delayed. Dry stays at frame n.
    ret=np.pad(ret[:-256],((256,0),(0,0)))
    mix=np.clip((np.arange(len(x))+1-256)*80,0,(17695*84+63)//127)
    z=x[:,None]+((ret-x[:,None])*mix[:,None]+16384)//32768
    assert np.max(abs(z))<=22528
    return z.astype('<i2')
stats={}
for path in sorted((d/'listen').glob('* - Dry.wav')):
    name=path.name[:-10]
    rate,dry=wavfile.read(path)
    assert rate==44100 and np.array_equal(dry[:,0],dry[:,1])
    def through(version):
        raw=subprocess.run([d/('through-'+version)],input=dry[:,0].tobytes(),stdout=subprocess.PIPE,check=True)
        return np.frombuffer(raw.stdout,'<i2').reshape(-1,2)
    assert np.array_equal(through('r1'),wavfile.read(d.parent/'F09-R1-review'/'Listen'/(name+' - Clouds.wav'))[1])
    app=through('corrected')
    fixed=render(dry[:,0],False)
    assert np.array_equal(fixed,app),(name,np.max(abs(fixed-app)),np.nonzero(fixed-app)[0][:8])
    ref=render(dry[:,0],True)
    wavfile.write(d/'listen'/(name+' - Original corrected 32k.wav'),44100,ref)
    err=app.astype(float)-ref
    stats[name]=dict(frames=len(app),fixed_mismatches=0,peak_error_counts=float(abs(err).max()),
        rms_error_counts=float(np.sqrt((err**2).mean())),
        snr_db=float(10*np.log10((ref.astype(float)**2).mean()/(err**2).mean())))
    print('PASS',name,stats[name],flush=True)
(d/'logs/legacy-bridge.json').write_text(json.dumps(stats,indent=2)+'\n')
