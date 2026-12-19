# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly
from scipy.io.wavfile import write
import json,csv
rate=20_000_000/510
report=[]
for p in sorted(Path('.').glob('*.f32')):
    a=np.fromfile(p,dtype='<f4').astype(float)
    rows=list(csv.DictReader(p.with_suffix('.csv').open()))
    assert a.size==64000 and np.isfinite(a).all() and len(rows)==1600
    assert rows[-1]['held']=='0'
    info=dict(file=p.name,native=rate,peak=float(abs(a).max()),dc=float(a.mean()),
              events=[[int(row['block']),row['event']] for row in rows if row['event']])
    if 'articulation' in p.name:
        assert all(rows[t]['held']=='1' for t in (8,160,350,660))
        assert rows[650]['held']=='0' and int(rows[660]['vca'])>int(rows[650]['vca'])
        assert all((int(rows[i]['lfo_phase'])-int(rows[i-1]['lfo_phase']))%65536==256 for i in range(10,159))
        assert len(set(r['step'] for r in rows))>3
    elif 'saw-bass' not in p.name:
        note=int(p.stem.split('-')[-1])
        target=440*2**((note-69)/12)
        v=a[100*40:990*40]
        n=262144
        spectrum=np.abs(np.fft.rfft((v-v.mean())*np.hanning(len(v)),n))
        k=round(n*target/rate)
        k=k-12+np.argmax(spectrum[k-12:k+13]);x,y,z=np.log(np.maximum(1e-20,spectrum[k-1:k+2]))
        assert spectrum[k] > max(spectrum)*.05
        hz=(k+.5*(x-z)/(x-2*y+z))*rate/n
        info.update(note=note,hz=float(hz),cents=float(1200*np.log2(hz/target)))
    # Exact rational rate conversion. Fixed attenuation, no per-render gain matching.
    wav=resample_poly(a,153,125)*0.4
    assert np.abs(wav).max()<1.0
    write(p.with_suffix('.wav'),48000,np.rint(wav*32767).astype('<i2'))
    report.append(info)
assert len(report)==28
Path('reference.json').write_text(json.dumps(report,indent=2))
for mode in ('hd','original'):
    subset=[r for r in report if r['file'].startswith(mode)]
    pitch=[abs(x['cents']) for x in subset if 'cents' in x]
    print(mode,len(subset),'captures. abs cents p95 / max',np.percentile(pitch,95),max(pitch),'raw peak',max(x['peak'] for x in subset))
