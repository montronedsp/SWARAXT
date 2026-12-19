# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Only the released board's 13 FX tables and post-DAC coefficients."""
import hashlib
from pathlib import Path
import re
import sys

base = Path(__file__).resolve().parents[3] / 'Source/Engine/DspBoard'
def read(filename, expected):
    raw = (base / filename).read_bytes()
    if hashlib.sha256(raw).hexdigest() != expected:
        raise ValueError(filename)
    return raw.decode()

read('BoardEffects.cpp','0f9fb242f44f0babde92d979ee2ccce4480c9aabe1cd7eafb8fd8a7f3f113276')
read('BoardArithmetic.h','48d9fbb818209a605fe69745555760d70c8ef14ae42c9a1a31acbb78252b794b')
resources = read('BoardResources.cpp','d40a9504d0ab5358ff0f4d08475919c79f6bae64906dc6f2430ab4e11a23b979')
dac = read('BoardPostDacFilter.h','06d208049122e5afa563ba438894abe0ba111d43c393e3e736cb24f33f870b2d')
lines = [resources.split('#include')[0], '#pragma once', '#include <stdint.h>']
for name in ('sine distortion fold comb_delays phase_increment delay_duration delay_decimation '
             'delay_filter_gain delay_phase_scaling tap_delay_duration tap_delay_decimation '
             'tap_delay_filter_gain pitch_ratio').split():
    match = re.search(r'const std::(uint\d+_t) \w+_res_' + name + r'\[(\d+)\] = (\{[^}]+\});', resources)
    dtype, size, data = match.groups()
    assert len(re.findall(r'\d+',data)) == int(size)
    lines.append(f'static const {dtype} fx_{name}[{size}] = {data};')
coeff = re.findall(r'\{\{ ([^{}]+?) \}\}', dac.split('sections_ {{')[1])
assert len(coeff) == 2
for i, row in enumerate(coeff):
    a0,*rest = map(float,row.split(','))
    assert a0 == 1 and len(rest) == 4
    for key,c in zip(('B1','B2','A1','A2'),rest):
        assert abs(c)<1.6
        lines.append(f'#define FX_{i}_{key} ({round(c*262144)})')
trim = float(re.search(r'dcCompensation = ([0-9.]+);',dac)[1])
lines.append(f'#define FX_TRIM ({round(trim*262144)})')
Path(sys.argv[1]).write_text('\n'.join(lines)+'\n')
