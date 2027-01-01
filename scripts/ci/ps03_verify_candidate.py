# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the candidate to captured Windows PCM before editing any oracle."""
from collections import Counter
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys

repo = Path.cwd()
evidence = repo / 'build' / 'ps03-final-check'
evidence.mkdir(parents=True, exist_ok=True)
approved = repo / 'build' / 'approved-windows' / 'B'
assert (approved / 'source.txt').read_text().strip() == '8eb0486efe5f8e44adc6e91b0ecc610192481f93'
build = repo / 'build' / os.environ['PRESET']
targets = {
    'SwaraXTAudioParityTests': r'GOLDEN classic .+ samples=\d+ hash=[a-f0-9]{16}',
    'SwaraXTDspFxIntegratedExactParityTests': r'GOLDEN integrated .+ samples=\d+ hash=[a-f0-9]{16}',
    'SwaraXTClassicDcBaselineTests': r'^Test .+ hash=[a-f0-9]{16} match=[01]',
    'SwaraXTClassicDcBypassDifferential': r'^Test .+ live=[a-f0-9]{16} blockedReplay=[a-f0-9]{16} blockedMatch=[01] bitMismatches=0 appliedMismatches=0',
    'SwaraXTHostSrcExactParityTests': r'GOLDEN src .+ samples=\d+ hash=[a-f0-9]{16}',
    'SwaraXTDspFxNativeExactParityTests': r'GOLDEN native .+ samples=\d+ hash=[a-f0-9]{16}',
}
extra = ('SwaraXTIR3109BoardTests', 'SwaraXTIR3109SolverTests', 'SwaraXTFilterQualityOwnershipTests')
subprocess.run(['cmake','--build',build,'--config','Release','--parallel','3','--target',
                *targets,*extra,'SwaraXTClassicMatrixCapture'],check=True)

def sha(path):
    with path.open('rb') as f: return hashlib.file_digest(f,'sha256').hexdigest()
def executable(name):
    exe, = (build/'Tests').rglob(name + ('.exe' if os.name=='nt' else ''))
    return exe

failure = []
for name in (*targets,*extra,'SwaraXTClassicMatrixCapture'):
    case = evidence/name
    case.mkdir()
    args = [executable(name)]
    if name == 'SwaraXTClassicMatrixCapture':
        args.append(case/'matrix.bin')
    process = subprocess.run(args,cwd=case,env=dict(os.environ,SWARA_CURRENT_REFERENCE_DIR=str(case)),
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=420)
    (case/'run.log').write_bytes(process.stdout)
    actual='\n'.join(process.stdout.decode(errors='replace').splitlines())
    if name not in targets:
        print(name,'status',process.returncode,flush=True)
        if process.returncode:
            print(actual[-6000:],flush=True)
            failure.append(name)
        continue
    canonical=(approved/name/'run.log').read_text()
    old_status = json.loads((approved/'results.json').read_text())[name]['exit']
    act_rows=re.findall(targets[name],actual,re.M)
    ref_rows=re.findall(targets[name],canonical,re.M)
    expected_failure=Counter(re.findall(r'^FAIL: .*',canonical,re.M))
    actual_failure=Counter(re.findall(r'^FAIL: .*',actual,re.M))
    print(name,len(act_rows),'reference rows','old-golden exit',process.returncode,
          'exact match',act_rows==ref_rows,flush=True)
    if (not ref_rows or act_rows!=ref_rows or process.returncode!=old_status or
            actual_failure!=expected_failure):
        print('Missing / changed:',[x for x in ref_rows if x not in act_rows],flush=True)
        print('Unexpected:',[x for x in act_rows if x not in ref_rows],flush=True)
        print('Failure diagnostics:',actual_failure,flush=True)
        failure.append(name)
    input_files=list((approved/name).glob('input-*.json'))
    if len(input_files)!=len(list(case.glob('input-*.json'))):
        failure.append(name+' stimulus inventory')
    for path in input_files:
        if path.read_bytes()!=(case/path.name).read_bytes():
            failure.append(name+' stimulus '+path.name)
    files=list((approved/name).glob('*.f32'))
    raw=[x.name for x in files if sha(x)!=sha(case/x.name)]
    print(name,'raw differing',raw,flush=True)
    if len(files)!=len(list(case.glob('*.f32'))):
        failure.append(name+' output inventory')
if failure:
    print('Mismatches:',failure,flush=True)
    sys.exit(1)
