# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Build a standalone, deterministic corpus from the immutable F08 dry renders."""
import hashlib, json, subprocess, sys
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile

root, bank = Path(sys.argv[1]), Path(sys.argv[2])
take = np.fromfile(bank, '<i2').reshape(57,76800)/32768.
rng = np.random.default_rng(91414)
manifest = {}
def emit(name, x, seconds=12, depth=.8, feedback=.48, stereo=False, changes=False):
    a = root / 'golden'
    a.mkdir(exist_ok=True)
    data = np.zeros((seconds*1000,67),'<f4')
    data[:,0]=data[:,2]=depth
    data[:,1]=feedback
    if changes:
        for i in range(len(data)):
            if i>=500:
                d = (i//125)%8/7
                data[i,:3]=[d,1-d,d]
    if not stereo: x=np.repeat(np.asarray(x)[:,None],2,axis=1)
    data[:,3:]=np.pad(x,((0,seconds*32000-len(x)),(0,0))).reshape(-1,64)
    encoded=data.tobytes()
    wavfile.write(a/(name+'-in.wav'),32000,data[:,3:].reshape(-1,2))
    entry={'input_sha256':hashlib.sha256(encoded).hexdigest(),'seconds':seconds,'depth':depth,'feedback':feedback,'changes':changes}
    for wet in (0,1):
        output=subprocess.run([root/'original-render',str(wet)],input=encoded,stdout=subprocess.PIPE,check=True).stdout
        out=np.frombuffer(output,'<f4').reshape(-1,2)
        assert np.isfinite(out).all() and len(out)==32000*seconds
        key='wet' if wet else 'mix'
        entry[key+'_sha256']=hashlib.sha256(output).hexdigest()
        wavfile.write(a/(name+'-'+key+'.wav'),32000,out)
    manifest[name]=entry

emit('impulse',[1.])
emit('left',[[1.,0.]],stereo=True)
emit('right',[[0.,1.]],stereo=True)
emit('anti',[[1.,-1.]],stereo=True)
emit('maximum',[1.],40,1.,1.)
emit('dark',[1.],16,.95,0.)
emit('silence',[],4)
t=np.arange(6400)/32000
emit('percussion',np.sin(2*np.pi*(56*t+6*(1-np.exp(-58*t))))*np.exp(-30*t))
emit('noise',rng.uniform(-1,1,12000))
emit('saw',.48*signal.sawtooth(2*np.pi*110*np.arange(96000)/32000))
for ident,name in [(10,'resonant-bass'),(3,'wavetable'),(5,'fm-bell'),(4,'cz-metallic'),(6,'formant'),(9,'motion')]:
    # Real FM1 notes, re-sliced on a 125 BPM sixteenth grid.
    src=signal.resample_poly(take[ident-1],320,441)
    beats=np.zeros(16*3840+12000)
    for i,k in enumerate([0,2,3,6,8,11,12,14]):
        pos=[2304,16800,5700,27700][i%4]
        beats[k*3840:k*3840+7680]+=src[pos:pos+7680]*signal.windows.tukey(7680,.12)
    emit(name,beats)
emit('automation',np.tile(beats,2),14,changes=True)
emit('rail',np.r_[np.ones(32000),-np.ones(32000),np.tile([1.,-1.],16000)],32,1.,1.)
(root/'golden/manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
print('PASS independent Clouds reference',len(manifest),'cases',sum(m['seconds'] for m in manifest.values()),'seconds per mode')
