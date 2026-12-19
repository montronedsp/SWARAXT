# SPDX-License-Identifier: GPL-3.0-or-later
import numpy as np, wave, os
from pathlib import Path
from PIL import Image
log=Path(os.environ.get('FM_SMOKE_LOG',Path(os.environ['FM_ROOT'])/'evidence/f01c-host.log')).read_text()
assert log.count("settings 0 saved")==1,log[-600:]
assert "90 60 100" in log and "80 60 0" in log
for p in Path("build/host").glob('*.ppm'):
    im=Image.open(p)
    assert im.size==(240,240)
    im.save(p.with_suffix(".png"))
for name in ['smoke','default']:
    with wave.open('build/host/'+name+'.wav') as f:
        assert f.getframerate()==44100 and f.getsampwidth()==2
        a=np.frombuffer(f.readframes(f.getnframes()),dtype='<i2').astype('int32').reshape(-1,f.getnchannels())
    assert a.shape[1]==2 and np.array_equal(a[:,0],a[:,1])
    assert 500<abs(a).max()<32767
    if name=='smoke':
        for lo,hi in [(160,400),(1180,1450),(1750,1880)]:assert abs(a[lo*441//10:hi*441//10]).max()>500
        assert not a[-4400:].any()
    print(name,len(a),'frames per channel, peak',abs(a).max())

with wave.open('build/host/owners.wav') as f:
    b=np.frombuffer(f.readframes(f.getnframes()),dtype='<i2').astype('int32').reshape(-1,2)
for ms in (330,730,1310,1660): assert abs(b[ms*441//10:ms*441//10+600]).max()>500,ms
for ms in (520,970,1530,1990): assert not b[ms*441//10:ms*441//10+600].any(),ms
print("PASS USB, TRS, two channels, local hold, CC123, octave release, panic")
