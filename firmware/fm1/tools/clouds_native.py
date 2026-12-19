# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Independent 44.1 kHz mix, reference comparison and quiet-tail diagnostics."""
import json,subprocess,sys
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile
from PIL import Image
work=Path(sys.argv[1])
r=work.parent
folder=work/'listen'
folder.mkdir(exist_ok=True)
logs=work/'logs'
report={}
def db(x):return float(20*np.log10(max(1.e-12,float(x))))
def rms(x):return np.sqrt(np.mean(np.square(x.astype(float))))
def render(x,mode,decay=108,damp=67):
    raw=subprocess.run([work/'native-fast',str(mode),str(decay),str(damp)],input=x.astype('<i2').tobytes(),stdout=subprocess.PIPE,check=True).stdout
    y=np.frombuffer(raw,'<i4').reshape(-1,2)
    assert len(y)==len(x)
    return y
def metrics(z):
    x=z.astype(float)/32768
    sub=signal.sosfilt(signal.butter(3,20,fs=44100,output='sos'),x,axis=0)
    hi=signal.sosfilt(signal.butter(6,16000,btype='high',fs=44100,output='sos'),x,axis=0)
    return dict(peak=int(np.max(np.abs(z.astype(int)))),mean_counts=z.mean(0).tolist(),
        rms_dbfs=db(rms(x)),sub20_dbfs=db(rms(sub)),high16k_dbfs=db(rms(hi)),
        correlation=float(np.corrcoef(x.T)[0,1]),tail_peak_100ms=int(np.max(abs(z[-4410:]))))
def decay(y,rate):
    def fit(z):
        e=np.cumsum(np.sum(z[::-1]**2,axis=1))[::-1]
        dbs=10*np.log10(np.maximum(e/e[0],1e-14))
        i=np.where((dbs<=-5)&(dbs>=-25))[0]
        if len(i)<100:return None
        return float(-60/np.polyfit(i/rate,dbs[i],1)[0])
    result={}
    for hz in [63,125,250,500,1000,2000,4000,8000]:
        z=signal.sosfilt(signal.butter(3,[hz/np.sqrt(2),hz*np.sqrt(2)],'bandpass',fs=rate,output='sos'),y,axis=0)
        result[hz]=dict(t20_rt60_s=fit(z),energy_db=db(np.sqrt((z*z).sum()/2)))
    return result
for key,name in [(10,'Resonant Bass'),(3,'Wavetable Tone'),(5,'FM Bell'),(4,'CZ Metallic'),(6,'Vowel Formant'),(9,'Sequenced Motion')]:
    dry=np.fromfile(work/f'demo-{key}-0.pcm','<i2').reshape(-1,2)
    assert len(dry)==2240*256 and np.array_equal(dry[:,0],dry[:,1])
    prior=r/'F09-R1-review/Listen'
    assert np.array_equal(wavfile.read(prior/(name+' - Dry.wav'))[1],dry)
    x=dry[:,0].astype(np.int64)
    prior_rate,prior_wet=wavfile.read(prior/(name+' - Clouds.wav'))
    assert prior_rate==44100 and prior_wet.shape==dry.shape
    wavfile.write(folder/(name+' - Dry.wav'),44100,dry)

    report[name]={'Dry':metrics(dry),'R1 32k':metrics(prior_wet)}
    ref=render(x,3).astype(float)
    for mode,label in [(1,'44k 12bit'),(2,'44k Fine')]:
        # Historical comparison only. The device runs the Fine path exclusively.
        rate,previous=wavfile.read(r/'F09-R2-review'/'Listen'/(name+' - '+label+'.wav'))
        assert rate==44100
        y=previous if mode==1 else np.fromfile(work/f'demo-{key}-1.pcm','<i2').reshape(-1,2)
        assert np.array_equal(previous,y)
        assert np.any(y[:,0]!=y[:,1]) and np.array_equal(y[:1024],dry[:1024])
        ret=render(x,mode).astype(np.int64)
        mix=np.clip((np.arange(len(x))+1-256)*80,0,(17695*84+63)//127)
        delta=(np.pad(ret[:-256],((256,0),(0,0)))-x[:,None])*mix[:,None]
        expected=x[:,None]+(delta+16384)//32768
        assert np.max(abs(expected))<=22528 and np.array_equal(expected,y)
        assert np.any(y[44100*4:]!=dry[44100*4:])
        item=metrics(y)
        item['oracle_mismatches']=0
        item['wet_error_vs_q21_dbfs']=db(rms(ret-ref)/32768)
        item['wet_tail_error_vs_q21_dbfs']=db(rms(ret[44100*4:44100*6]-ref[44100*4:44100*6])/32768)
        report[name][label]=item
        if mode==2:wavfile.write(folder/(name+' - '+label+'.wav'),44100,y)
    a,b=[report[name][k]['wet_error_vs_q21_dbfs'] for k in ('44k 12bit','44k Fine')]
    assert b<a
    print('PASS',name,'Fine matches R2 and wide reconstruction. Wet error vs Q21, dBFS',round(a,2),round(b,2),flush=True)
    # Feed the exact board-only output into the independent tank and
    # reconstruct the one-block wet return. No direct synth tap or extra send.
    orig,board,wet=[np.fromfile(work/f'board-{key}-{t}.pcm','<i2').reshape(-1,2)
                    for t in ('orig','fine','wet')]
    assert np.array_equal(board[:,0],board[:,1]) and np.array_equal(orig[:,0],orig[:,1])
    assert not np.array_equal(board,dry) and not np.array_equal(board,orig)
    x=board[:,0].astype(np.int64)
    ret=render(x,2).astype(np.int64)
    expected=x[:,None]+((np.pad(ret[:-256],((256,0),(0,0)))-x[:,None])*mix[:,None]+16384)//32768
    assert np.max(abs(expected))<=22528 and np.array_equal(expected,wet)
    assert np.any(wet[:,0]!=wet[:,1])
    for tag,z in [('Board Orig',orig),('Board Fine',board),('Board Fine + Clouds',wet)]:
        report[name][tag]=metrics(z)
        wavfile.write(folder/(name+' - '+tag+'.wav'),44100,z)
    print('PASS',name,'post-board send and Fine stereo return, exact',len(wet),'frames',flush=True)
(logs/'demos.json').write_text(json.dumps(report,indent=2)+'\n')
for ms in [240,400,600,1020,1100,1700,2350]:
    x=Image.open(work/f'panel-{ms}.ppm')
    x.resize((720,720),Image.Resampling.NEAREST).save(work/f'panel-{ms}.png')
# Same physical impulse amplitude (one full-scale sample at each native rate).
# Do not compare PCM across different delay grids. Compare decay by band.
bands={}
for name,depth,damp,seconds in [('impulse',102,66,12),('maximum',127,0,40),('dark',121,127,16)]:
    fs,original=wavfile.read(r/'F09-review/Reference32'/(name+'-wet.wav'))
    assert fs==32000
    v={'Original':decay(original.astype(float),fs)}
    x=np.zeros(44100*seconds,np.int16);x[0]=32767
    for mode,label in [(1,'12bit'),(2,'Fine')]:
        y=render(x,mode,depth,damp).astype(float)/32768
        v[label]=decay(y,44100)
    bands[name]=v
    print('1 kHz T20 extrapolation',name,{k:round(m[1000]['t20_rt60_s'],3) for k,m in v.items()},flush=True)
(logs/'native-decay.json').write_text(json.dumps(bands,indent=2)+'\n')
# A quiet, exactly periodic tone exposes quantization across the entire
# network. Analyze error vs the same delay grid with Q21 memory, retaining
# the intentional slow pitch motion in both signals.
tones={}
for level in [-24,-48,-60]:
    x=np.rint(32768*10**(level/20)*np.sin(2*np.pi*997*np.arange(44100*4)/44100)).astype(np.int16)
    y=render(x,3)[44100:].astype(float)
    tones[level]={}
    for mode in [1,2]:
        z=render(x,mode)[44100:].astype(float)
        e=z-y
        tones[level][mode]=dict(snr_db=db(rms(y)/rms(e)),error_dbfs=db(rms(e)/32768),
            hf_error_dbfs=db(rms(signal.sosfilt(signal.butter(4,8000,'high',fs=44100,output='sos'),e,axis=0))/32768))
    print('997 Hz',level,'dBFS wet precision SNR',*[round(x['snr_db'],2) for x in tones[level].values()])
    assert tones[level][2]['snr_db']>tones[level][1]['snr_db']
(logs/'tones.json').write_text(json.dumps(tones,indent=2)+'\n')
