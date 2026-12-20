# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Cross-check actual captured FM-1 records with the original VST states."""
import csv
import json
import math
from pathlib import Path
import struct
import sys
import wave
import numpy as np

fm1=sys.argv[3:]==['--fm1']
assert len(sys.argv)==3 or fm1
out,ev=map(Path,sys.argv[1:3])
host=out/'build/host'
data=json.loads((out/'factory.json').read_text())
raw=(host/'recall.bin').read_bytes()
assert len(raw)==57*89 and len(data)==57
# Decode on the read side independently of the compiler's aggregate initializers.
max_error=0
for i,(name,p) in enumerate(data):
    record=raw[i*89:(i+1)*89]
    shape,timbre,semi=(record[11:13],record[13:15],struct.unpack_from('bb',record,15))
    detune,op,bal,sub,noise,subshape,mask,trim,cut,res=record[17:27]
    assert (op,detune)==(p['osc1.option'],p['osc2.option'])
    assert (bal,sub,noise,subshape)==tuple(p['mix.'+k] for k in ('balance','sub','noise','subShape'))
    resonance=int(63*p['filter_resonance']+.5)
    if fm1 and i==12:
        assert name=='Follow!' and resonance==51 and p['filter.shruthi_env']==32
        resonance=30
        p={**p,'filter.shruthi_env':12}
    assert mask==15 and trim==0 and res==resonance
    for j in range(2):
        def match(values,prefix,suffixes):
            assert tuple(values)==tuple(p[prefix+'.'+s] for s in suffixes.split()),(name,prefix)
        match([shape[j],timbre[j],semi[j]],f'osc{j+1}','shape parameter range')
        match(record[27+j*4:31+j*4],f'env{2-j}','attack decay sustain release')
        match(record[35+j*6:41+j*6],f'lfo{j+1}','waveform rate attack retrigger sync division')
    for j in range(12):
        match(struct.unpack_from('bBB',record,47+j*3),f'mod.row{j+1}','amount source destination')
    match(record[83:85],'filter','shruthi_env shruthi_lfo')
    fine,track,reserved=struct.unpack_from('<hbB',record,85)
    assert not reserved and abs(track/100+.5-p['filter_key_tracking'])<1e-6
    hz=20000*2**((cut+fine/256-254)/24)
    max_error=max(max_error,abs(1200*math.log2(hz/p['filter_cutoff'])))
assert max_error<=.201,max_error
print(f'PASS 57 captured records, oscillator, mixer, envelopes, LFOs, matrix and filter. Max base cutoff discrepancy {max_error:.4f} cents')
pcm=np.fromfile(host/'factory.pcm',dtype='<i2').reshape(57,300*256)
assert np.all(np.abs(pcm.astype(float)).max(axis=1)<20480)
def write(title,clips):
    with wave.open(str(ev/(title+'.wav')),'wb') as w:
        w.setparams((1,2,44100,0,'NONE',''))
        for a in clips:w.writeframes(a.tobytes())
write('All-57-raw',pcm)
# Apply the same 15 ms fade at each end only in the listening reel.
clips=pcm.astype(float)
ramp=np.linspace(0,1,662)
clips[:,:662]*=ramp
clips[:,-662:]*=ramp[::-1]
clips=np.rint(clips).astype('<i2')
write('Factory-tour',[clips[j-1] for j in [1,3,5,6,7,10,12,21,29,44,52,57]])
write('All-57',clips)
with (ev/'audition.csv').open('w',newline='') as f:
    rows=csv.writer(f)
    rows.writerow(['id','title','start_seconds','peak','rms','mean','end_peak_50ms'])
    for j,a in enumerate(pcm.astype(float)):
        assert a.std()>1 and np.isfinite(a).all()
        rows.writerow([j+1,data[j][0],round(j*len(a)/44100,3),int(abs(a).max()),
                       round(np.sqrt(np.mean(a*a)),3),round(a.mean(),3),int(abs(a[-2205:]).max())])
print(f'PASS {pcm.size} Classic host frames, max {abs(pcm).max()}, nonconstant signal in all 57 programs')
