# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Read only the retained original SWARA XT captures at their original offsets."""
import os
from pathlib import Path
import numpy as np
root=Path(os.environ['FM_ROOT'])
data=np.fromfile('f02-legacy.bin','u1').reshape(13,1600,41)
names=[f'{w}-{note}' for w in [1,2,3] for note in [36,57,69,84]]+['saw-bass']
for name,take in zip(names,data):
    prefix=root/'out/captures'/('original-'+name)
    ref=np.fromfile(prefix.with_suffix('.f32'),'<f4').astype(float)*128
    gain=np.loadtxt(prefix.with_suffix('.csv'),delimiter=',',skiprows=1,usecols=(4,))
    port=take[:,1:].astype(float).flatten()-128
    spectrum=lambda src:np.fft.rfft(src.reshape(10,6400)*np.hanning(6400))
    mismatches=np.sum(port!=ref)
    env=np.sum(take[:,0]!=gain)
    delta=np.max(abs(spectrum(port)-spectrum(ref)))
    print(name,'raw mismatches',mismatches,'VCA mismatches',env,'complex FFT delta',delta)
    assert mismatches==0 and env==0 and delta==0
print('PASS 13 immutable SWARA captures, 832000 native samples, 20800 gain blocks, 130 Hann spectra')
pcm=np.fromfile('f02-pitch.pcm','<i2').reshape(127,2,44100)
time=np.arange(44100)/44100
window=np.hanning(44100)
errors=[]
grid=np.loadtxt('pitch/steps.csv',delimiter=',')
for n,take in enumerate(pcm,1):
    hz=440*2**((n-69)/12)
    # Locate the fundamental on the pinned SWARA phase grid before unwrapping.
    table=grid[n,1]
    z=np.sum(take*window*np.exp(-2j*np.pi*table*time),axis=1)
    assert np.min(np.abs(z))>100000
    measured=table+np.angle(z[1]*np.conj(z[0])*np.exp(-2j*np.pi*table))/(2*np.pi)
    errors.append([n,measured,1200*np.log2(measured/hz)])
np.savetxt(Path(os.environ["FM_EVIDENCE"])/'pitch.csv',errors,delimiter=',',fmt=['%d','%.9f','%.7f'],
           header='midi,hz,cents',comments='')
worst=max(abs(e[2]) for e in errors)
print('Measured F02 dry saw worst deviation in cents, MIDI 1..127',worst)
assert worst<1
