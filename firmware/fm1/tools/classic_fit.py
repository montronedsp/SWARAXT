#!/usr/bin/env python3
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Factor the pinned SWARA Eco fractional phase. No audio from the test set is used."""
import hashlib
from pathlib import Path
import re
import sys
import numpy as np

out = Path(sys.argv[1])
rom = (out/'classic_rom.h').read_bytes()
assert hashlib.sha256(rom).hexdigest() == 'f34486cae67549df96ae084eace1bb860f7d5dd8f17798e5addefcc0f2e20329'
values = np.array([int(n) for n in re.findall(r'-?\d+', rom.decode().split('odd_phase[128]={')[1])])
assert len(values) == 128
exponents = 15 + np.floor(np.log2(255-2*np.arange(128))).astype(int)
half = np.ldexp(values.astype(float), -exponents)
target = np.r_[half, half[::-1]]

# The alternating box has odd symmetry. With five boxes the two
# outside weights must also have opposite signs for a symmetric result.
box = np.array([1.])
for _ in range(5):
    box = np.convolve(box, (-1.)**np.arange(8)/8)
basis = np.zeros((256,30))
for i in range(16):
    basis[127-i,i] = 1.
for i in range(14):
    start = 2+8*i
    basis[start:start+36,16+i] = box
basis = basis + basis[::-1]
weights, _, rank, _ = np.linalg.lstsq(basis,target,rcond=1e-10)
assert rank == 30
q = np.floor(np.log2(32767/np.abs(weights))).astype(int)
coeff = np.rint(np.ldexp(weights,q)).astype(int)
assert min(q) >= 15 and max(q) <= 31
assert np.max(np.abs(coeff)) <= 32767
# Both histories are bounded by +/-32768. Prove signed multiply, bias,
# partial sum and rounded output fit. The smaller shift belongs to down.
assert np.all(np.abs(coeff)*65536 + (1 << (q-9)) < 2**31)
rounded = np.ldexp(coeff.astype(float),-q)
assert np.sum(np.abs(rounded))*2 < 4.
kernel = basis @ rounded
error = kernel-target
peak = np.max(np.abs(np.fft.rfft(error,65536)))
assert np.array_equal(kernel,kernel[::-1])
assert peak < 10**(-70/20)
print('Fractional FIR, 16 center + 14 outer pairs, 5 alternating width-8 sums, 127.5-sample center')
print('Peak complex error vs F03-B, dB',20*np.log10(peak),'RMS impulse error dB',20*np.log10(np.linalg.norm(error)))
print('DC sums B and C',target.sum(),kernel.sum(),'max phase-pair L1',2*sum(abs(rounded)))
lines=['// Generated from the pinned Eco phase by tools/classic_fit.py.',
       '// SPDX-License-Identifier: GPL-3.0-or-later']
for i,(k,bits) in enumerate(zip(coeff,q)):
    if i<16:
        lines.append(f'INNER({127-i},{128+i},{k},{bits})')
    else:
        j=2+8*(i-16)
        lines.append(f'OUTER({j},{220-j},{k},{bits})')
(out/'classic_pairs.inc').write_text('\n'.join(lines)+'\n')
np.savetxt(out/'classic-kernel.csv',np.c_[target,kernel,error],delimiter=',',
           header='F03_B,F03_C,difference',comments='')
