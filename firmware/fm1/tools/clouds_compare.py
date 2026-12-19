# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Compare 32 kHz wet returns before the output converter or dry crossfade."""
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile
import json,sys,hashlib,subprocess
root=Path(sys.argv[1])
review=Path(sys.argv[4]) if len(sys.argv)>4 else None
ref=review/'Reference32' if review else root/'golden'
def check_audio(name,data):
    if review:
        rate,previous=wavfile.read(review/'Fixed32'/name)
        assert rate==32000 and previous.dtype==data.dtype and previous.tobytes()==data.tobytes(),name
    else:
        wavfile.write(root/'audio'/name,32000,data)
stats={}
def db(x):return float(20*np.log10(max(1.e-12,float(x))))
def rms(x):return np.sqrt(np.mean(np.square(x)))
def measures(x):
    rms0=rms(x)
    return dict(peak=float(np.max(abs(x))),rms_db=db(rms0),dc=x.mean(axis=0).tolist(),
        correlation=float(np.corrcoef(x.T)[0,1]) if rms0 else None,
        side_db=db(rms(x[:,0]-x[:,1])/2),sub20_db=db(rms(signal.sosfilt(signal.butter(4,20,fs=32000,output='sos'),x,axis=0))),
        tail_db=db(rms(x[-32000:])),last_nonzero_s=float(np.max(np.nonzero(x)[0],initial=0)/32000))
def decay(x):
    # Schroeder T20 extrapolation, no forced fit through the truncated tail.
    bands={}
    for hz in [63,125,250,500,1000,2000,4000,8000]:
        y=signal.sosfilt(signal.butter(3,[hz/np.sqrt(2),hz*np.sqrt(2)],'bandpass',fs=32000,output='sos'),x,axis=0)
        e=np.cumsum(np.sum(y[::-1]**2,axis=1))[::-1]
        dbs=10*np.log10(np.maximum(e/e[0],1e-14))
        i=np.where((dbs<=-5)&(dbs>=-25))[0]
        fit=np.polyfit(i/32000,dbs[i],1) if len(i)>100 else None
        bands[hz]=dict(energy_db=db(np.sqrt(e[0]/2)),rt60_estimate_s=float(-60/fit[0]) if fit is not None and fit[0]<0 else None)
    return bands

for name,meta in json.loads((ref/'manifest.json').read_text()).items():
    x=wavfile.read(ref/(name+'-in.wav'))[1]
    y=wavfile.read(ref/(name+'-wet.wav'))[1]
    data=np.zeros((len(x)//32,67),'<f4')
    data[:,3:]=x.reshape(-1,64)
    data[:,0]=data[:,2]=meta['depth']
    data[:,1]=meta['feedback']
    if meta['changes']:
        for i in range(500,len(data)):
            z=(i//125)%8/7
            data[i,:3]=[z,1-z,z]
    assert hashlib.sha256(data.tobytes()).hexdigest()==meta['input_sha256']
    assert hashlib.sha256(y.tobytes()).hexdigest()==meta['wet_sha256']
    raw=subprocess.run([root/sys.argv[2],'render'],input=data.tobytes(),stdout=subprocess.PIPE,check=True).stdout
    v=np.frombuffer(raw,'<f4').reshape(-1,2)
    if len(sys.argv)>3:
        fast=subprocess.run([root/sys.argv[3],'render'],input=data.tobytes(),stdout=subprocess.PIPE,check=True).stdout
        assert raw==fast
    assert y.shape==v.shape and np.isfinite(v).all()
    if name in ['silence','anti']:assert not v.any() and not y.any()
    if name=='left':left=v.copy()
    if name=='right':assert np.array_equal(v,left)
    check_audio(name+'-B-wet.wav',v)
    mix=x+(v-x)*(.54*data[:,2].repeat(32)[:,None])
    check_audio(name+'-B-mix.wav',mix)
    y,v=y.astype(float),v.astype(float)
    err=v-y
    m=dict(original=measures(y),fixed=measures(v),error_db=db(rms(err)),peak_error=float(abs(err).max()),
        snr_db=db(rms(y))-db(rms(err)),hash=hashlib.sha256(raw).hexdigest())
    if name in ('impulse','maximum','dark'):
        m.update(original_bands=decay(y),fixed_bands=decay(v))
        spec=[np.abs(np.fft.rfft(t[:64000],axis=0)) for t in (y,v)]
        np.savetxt(root/'audio'/(name+'-response.csv'),np.c_[np.arange(0,32001,16)/2,spec[0][::16],spec[1][::16]],delimiter=',',header='Hz,ref_L,ref_R,fixed_L,fixed_R')
    # Fixed-point differences are permitted. These regression bounds
    # cover the decay envelope, stereo image and unscaled return.
    assert m['peak_error']<.005
    if name not in ('anti','silence'):
        assert abs(m['original']['correlation']-m['fixed']['correlation'])<.01
        assert abs(m['original']['rms_db']-m['fixed']['rms_db'])<.15
    if 'fixed_bands' in m:
        for f,b in m['fixed_bands'].items():
            assert abs(b['rt60_estimate_s']-m['original_bands'][f]['rt60_estimate_s'])<.1
    print('%-16s SNR %6.2f peak err %.6f tail %5.1f / %5.1f dB  last %6.2f / %6.2f  peak %.5f'%(name,m['snr_db'],m['peak_error'],m['original']['tail_db'],m['fixed']['tail_db'],m['original']['last_nonzero_s'],m['fixed']['last_nonzero_s'],m['fixed']['peak']),flush=True)
    stats[name]=m
(root/'logs/numerical.json').write_text(json.dumps(stats,indent=2)+'\n')
