# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the existing circuit benchmark with the original correction."""
from pathlib import Path
import csv
import os
import statistics
import subprocess

repo = Path.cwd()
old = repo.parent/'ps03-performance-baseline'
frozen='9112af565ae9219e8bd0537e07e508caa9393742'
subprocess.run(['git','worktree','add','--detach',old,frozen],check=True)
build = repo/'build'/'ps03-final-check'/'performance'
build.mkdir(parents=True,exist_ok=True)
generated = repo/'build'/os.environ['PRESET']/'generated'
for label,source in (('approved',old),('candidate',repo)):
    compiler=os.environ.get('CXX','c++')
    subprocess.run([compiler,'-O3','-DNDEBUG','-std=c++17',
        '-DSWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1','-DSWARAXT_ENABLE_IR3109_SOLVER_TESTS=1',
        '-DSWARAXT_IR3109_SOLVER_TRACE=0','-I'+str(generated),'-I'+str(source/'Source'),
        str(source/'Tests/Filter/ProductionSolverTestsMain.cpp'),'-o',str(build/label)],check=True)
samples=[]
for i,label in enumerate(['approved','candidate','candidate','approved']):
    trace=build/f'{i}-{label}.csv'
    with trace.open('xb') as f:subprocess.run([build/label],cwd=build,stdout=f,check=True)
    with trace.open() as f:
        samples.append({(r['factor'],r['budget'],r['cv'],r['resonance'],r['modulated']):
                       float(r['filter_ns_per_native']) for r in csv.DictReader(f)})
for quality,factor,budget in [('Eco','2','4'),('Normal','4','4'),('High','4','8')]:
    for res in ('0.0','0.5','1.0'):
        keys=[key for key in samples[0] if key[:2]==(factor,budget) and key[3]==res]
        changes=[100*(statistics.median(samples[i][k] for i in [1,2])
                       /statistics.median(samples[i][k] for i in [0,3])-1) for k in keys]
        print(quality,'resonance',res,'median change percent',round(statistics.median(changes),2),
              'range',round(min(changes),2),round(max(changes),2),flush=True)
