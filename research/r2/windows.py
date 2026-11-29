# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import hashlib
import os
import platform
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
out = Path(os.environ['RUNNER_TEMP']) / 'r2-circuit'
out.mkdir(exist_ok=True)
rel = Path('Engine/Filter/Circuit/Ir3109BoardCore.h')
src = (root / 'Source' / rel).read_text()
windows = os.name == 'nt'
if windows:
    print(platform.platform(), os.environ.get('PROCESSOR_IDENTIFIER'), os.environ['GITHUB_SHA'], flush=True)
    subprocess.run(['cl'], check=False)

def once(text, old, new):
    assert text.count(old) == 1
    return text.replace(old, new)

table = once(src, '        for (int k = 1; k <= 20; ++k)', '''        static constexpr std::array<double, 20> reciprocals = [] {
            std::array<double, 20> values{};
            for (int k = 1; k <= 20; ++k) values[k - 1] = 1.0 / static_cast<double>(k);
            return values;
        }();
        for (int k = 1; k <= 20; ++k)''')
table = once(table, 'DoubleDouble { 1.0 / static_cast<double>(k), 0.0 }', 'DoubleDouble { reciprocals[k - 1], 0.0 }')
counter = once(src, 'namespace swaraxt {', 'namespace swaraxt {\ninline unsigned long long r2Cutoffs{}, r2Previews{}, r2Stationary{}, r2AlreadyStopped{};')
counter = once(counter, '        const double chipCv', '        ++r2Cutoffs;\n        const double chipCv')
counter = once(counter, '            estimate += .72 * residual;', '''            const double previous = estimate;
            estimate += .72 * residual;
            ++r2Previews;
            if (std::memcmp(&estimate, &previous, sizeof(estimate)) == 0) {
                if (std::abs(residual) < 1.e-9) ++r2AlreadyStopped;
                else ++r2Stationary;
            }''')
counter = '#include <cstring>\n' + counter
begin = src.index('        for (int k = 1; k <= 20; ++k)')
end = src.index('        const int scale', begin)
step = """        term = multiplyExact(term, y);
        term = multiplyExact(term, DoubleDouble { 1.0 / divisor, 0.0 });
        sum = addExact(sum, term);
"""
expanded = src[:begin] + ''.join(step.replace('divisor', str(k) + '.0') for k in range(1,21)) + src[end:]
versions = [('original',src),('expanded',expanded)]
for kind, header in versions:
    d = out/kind/rel
    d.parent.mkdir(parents=True, exist_ok=True)
    d.write_text(header)
    exe = out/(kind+'.exe')
    fixture = root/'research/r2/circuit.cpp'
    if windows:
        cmd = ['cl','/nologo','/EHsc','/std:c++17','/O2','/DNDEBUG','/fp:precise','/DSWARAXT_ENABLE_IR3109_SOLVER_TESTS','/DSWARAXT_IR3109_SOLVER_TRACE=0','/I'+str(out/kind),'/I'+str(root/'Source'),'/FAs','/Fa'+str(out/(kind+'.asm')),'/Fe:'+str(exe),str(fixture)]
        if kind=='count': cmd.insert(1,'/DR2_COUNT')
    else:
        cmd = ['g++','-std=c++17','-O3','-DSWARAXT_ENABLE_IR3109_SOLVER_TESTS','-DSWARAXT_IR3109_SOLVER_TRACE=0','-I'+str(out/kind),'-I'+str(root/'Source'),str(fixture),'-o',str(exe)]
        if kind=='count': cmd.insert(1,'-DR2_COUNT')
    subprocess.run(cmd, cwd=out, check=True)

for scene in ('exp','boundaries','settled','modulated','envelope','resonance'):
    hashes = []
    for kind, _ in versions:
        bulk = out/'samples.bin'
        subprocess.run([out/(kind+'.exe'), scene, bulk], check=True)
        hashes.append(hashlib.sha256(bulk.read_bytes()).hexdigest())
        bulk.unlink()
    print(scene, 'output and state SHA-256', hashes, flush=True)
    assert len(set(hashes)) == 1
    if scene == 'boundaries':
        continue
    for repeat in range(9):
        for kind in (('original','expanded') if repeat%2==0 else ('expanded','original')):
            line=subprocess.check_output([out/(kind+'.exe'),scene,'-'], text=True).strip()
            print(f'time,{kind},{repeat},{line}', flush=True)
