# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
# Record unmodified interleaved FM-1 host output, including the actual Classic
# and Clouds code, separately from the isolated, level-matched board probes.
from corpus import *
import subprocess as sp,wave,hashlib
rows=[]
for p,edit in [(0,0),(6,0),(6,1),(7,0),(8,0),(8,1),(9,0),(10,0),(11,0),(12,0),(13,0),(14,0)]:
    renders={}
    for tag in ('live','dly'):
        dst=work/('app-'+tag+'.pcm')
        sp.run([work/('bench-'+tag),str(p),str(edit),dst],check=True,stdout=sp.DEVNULL)
        a=np.fromfile(dst,'<i4').reshape(-1,2)
        assert len(a)==1500*256 and np.max(np.abs(a))<32768 and np.any(a[:,0]!=a[:,1])
        v=a.astype('<i2')
        renders[tag]=v
        rows.append(dict(program=p,edit=edit,tag=tag,frames=len(a),left_mean=np.mean(a[:,0]),right_mean=np.mean(a[:,1]),peak=np.max(abs(a)),pcm16sha=hashlib.sha256(v.tobytes()).hexdigest()))
    assert np.array_equal(*renders.values())==(p in (0,9,10))
    if (p,edit) in [(6,1),(8,0),(14,0)]:
        path=root/'audio'/'13-Classic-Clouds'
        path.mkdir(exist_ok=True)
        for tag,v in renders.items():
            dest=path/('%02d-%s.wav'%(p,{'live':'91430','dly':'91431'}[tag]))
            with wave.open(str(dest),'wb') as f:
                f.setparams((2,2,44100,0,'NONE','not compressed'));f.writeframes(v.tobytes())
            with wave.open(str(dest),'rb') as f:assert f.readframes(len(v))==v.tobytes()
write('whole-app',rows)
print('PASS Classic, active Clouds, internal PLAY, wet service and 24 renders. Bypass and both Crush controls identical. Six stereo files verified.')
