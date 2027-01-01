# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Probe the arithmetic boundaries using captured binary32 board input."""
from pathlib import Path
import hashlib
import itertools
import os
import struct
import subprocess
import sys

repo = Path.cwd()
source = repo / 'Source'
data = Path(sys.argv[1]).resolve()
build = repo / 'build' / 'float-probe'
build.mkdir(parents=True, exist_ok=True)
frozen = '9112af565ae9219e8bd0537e07e508caa9393742'
header = 'Source/Engine/Filter/Circuit/Ir3109BoardCore.h'
pole = 'Source/Engine/Filter/Circuit/Ir3109Pole.h'
def content(path): return subprocess.check_output(['git', 'show', frozen + ':' + path], text=True)
core0 = content(header)
pole0 = content(pole)
marker = '        return static_cast<float>(lastOutput_);'
assert core0.count(marker) == 1
fixture = build / 'replay.cpp'
fixture.write_bytes((Path(__file__).parent / 'ps03_board_replay.cpp').read_bytes())

def replay(name, core, poletext, runtime=None):
    trial = build / name
    trial.mkdir()
    include = trial / 'Engine' / 'Filter' / 'Circuit'
    include.mkdir(parents=True)
    (include / 'Ir3109BoardCore.h').write_bytes(('#include <cstdio>\n' +
        core.replace('class Ir3109BoardCore {', 'inline bool recordTrace = false;\nclass Ir3109BoardCore {')
        .replace(marker,'''        static int tick = 0;
        if (recordTrace && tick++ < 24000)
        {
            static auto* f = std::fopen("pcm.f32", "wb");
            const auto sample = static_cast<float>(lastOutput_);
            std::fwrite(&sample, sizeof(sample), 1, f);
        }
''' + marker)).encode())
    (include / 'Ir3109Pole.h').write_bytes(poletext.encode())
    exe = trial / 'replay'
    subprocess.run(['c++', '-O3', '-DNDEBUG', '-std=c++17',
                    '-DSWARAXT_ENABLE_IR3109_SOLVER_TESTS=1', '-I'+str(trial), '-I'+str(source),
                    str(fixture), '-o', str(exe)], check=True)
    subprocess.run([exe, data], cwd=trial, check=True, stdout=subprocess.DEVNULL, env=runtime)
    raw = (trial/'pcm.f32').read_bytes()
    assert len(raw) == 96000
    sha=hashlib.sha256(raw).hexdigest()
    stock = build/'stock'/'pcm.f32'
    ref='f7f2048817be05536fa5b1c3b09293f1ff59db6fe307d628a2446bf92aaa65e6'
    different = [i for i,(a,b) in enumerate(zip(struct.iter_unpack('<I',stock.read_bytes()),
                                             struct.iter_unpack('<I',raw))) if a!=b]
    print(name, sha, 'diffs versus Linux standalone stock', len(different), different[:12], 'Win', sha==ref, flush=True)

if sys.platform == 'darwin':
    apple=Path(__file__).parent/'ps03_apple_controls.py'
    subprocess.run([sys.executable,apple],check=True)
    baseline=core0
    scoped=(repo/header).read_text()
    replay('stock',baseline,pole0)
    replay('board',scoped,pole0)
    replay('filewide','#pragma clang fp contract(off)\n'+baseline,pole0)
    sys.exit(0)

guard = '#if defined(_MSC_VER) && !defined(_DEBUG)'
args = ['std::tanh(feedbackArgument(output))',
        'std::tanh(coupled * kVcaDivider / (2 * kOtaThermalVoltageVolts))']
def wider(text, expr, function):
    assert text.count(expr) == 1, expr
    start = len('std::'+function+'(')
    arg = expr[start:-1]
    return text.replace(expr,'static_cast<double>(std::'+function+'(static_cast<long double>('+arg+')))')
replay('stock',core0,pole0)
replay('libm-no-fma',core0,pole0,dict(os.environ,GLIBC_TUNABLES='glibc.cpu.hwcaps=-AVX2,-FMA,-FMA4'))
for feedback,vca,ota in itertools.product((False, True),repeat=3):
    key = ''.join(a for a, b in zip(('feedback-', 'vca-', 'ota-'),(feedback,vca,ota)) if b)
    if not key: continue
    a,b=core0,pole0
    if feedback:a=wider(a,args[0],'tanh')
    if vca:a=wider(a,args[1],'tanh')
    if ota:b=wider(b,'std::tanh(differential / (2.0 * kOtaThermalVoltageVolts))','tanh')
    replay(key.rstrip('-'),a,b)
tan=wider(pole0,'std::tan(kPi * f / sampleRate_)','tan')
replay('wider-tan',core0,tan)
replay('existing-exp2-and-wider-tan',core0.replace(guard,'#if 1'),tan)
exp=core0
for control in ['Cutoff','Resonance','Vca']:
    expr=f'std::exp(-1 / (rate * k{control}CvTau))'
    exp=wider(exp,expr,'exp')
replay('wider-control-exp',exp,pole0)
all_wide=wider(wider(exp,args[0],'tanh'),args[1],'tanh').replace(guard,'#if 1')
all_poles=wider(tan,'std::tanh(differential / (2.0 * kOtaThermalVoltageVolts))','tanh')
replay('wider-all',all_wide,all_poles)
