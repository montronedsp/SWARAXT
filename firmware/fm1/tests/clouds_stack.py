# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Conservative direct-call frame inventory. Not a stack high-water measurement."""
from pathlib import Path
import re,sys,json
root=Path(sys.argv[1])
m=(root/'dinghy.map').read_text()
dis=(root/'dinghy.dis').read_text()
ranges={n:(int(a,16),int(z,16)) for a,z,n in re.findall(r'^([0-9a-f]+) .+ F \.text\s+([0-9a-f]+) (\S+)$',m,re.M)}
bins={int(a,16):line for a,line in re.findall(r'^\s*([0-9a-f]+):\s+([^\n]+)',dis,re.M)}
calls={}
def visit(name,stack=()):
    assert name not in stack,stack
    if name in calls:return calls[name]['bytes'],calls[name]['branch']
    addr,size=ranges[name]
    seq='\n'.join(bins[i] for i in range(addr,addr+size,2) if i in bins)
    assert seq and not re.search(r'\b(icall|fadd|fsub|fdiv|fmul)\b',seq)
    edges=set(re.findall(r'\bcall\s+[^<\n]*<([^ +]+)',seq))
    # Tail branches to a named function start are included as nested calls.
    for target in re.findall(r'\bgoto [^<\n]*<([^ +]+) :',seq):
        if target in ranges and target!=name:edges.add(target)
    save=0
    for group in re.findall(r'\[--sp\] = ([^#\n]+)',seq):
        for reg in group.strip().strip('{}').split(','):
            r=re.fullmatch(r'r(\d+)-r(\d+)',reg.strip())
            save+=4*(1+int(r[1])-int(r[2])) if r else 4
    local=sum(map(int,re.findall(r'\bsp \+= -(\d+)',seq)))
    total,branch=max((visit(child,stack+(name,)) for child in sorted(edges)),default=(0,[]))
    calls[name]=dict(bytes=local+save+total,branch=[name]+branch,local=local,saved=save,calls=sorted(edges))
    return local+save+total,[name]+branch
n,path=visit('fm1_alnk0_irq')
assert 'cloud_render' in calls and not calls['cloud_render']['calls']
assert 'cloud_service' not in calls and 'cloud_lfo_step' not in calls
assert n+28<7936 and '[--sp] = {psr, rets, reti}' in dis
print('Reachable symbols',len(calls),'largest direct-call path including 28-byte wrapper',n+28)
print(' -> '.join(path))
print('Wet branch + ISR and wrapper',28+calls['fm1_alnk0_irq']['local']+calls['fm1_alnk0_irq']['saved']+calls['cloud_render']['bytes'])
work,chain=visit('cloud_service')
assert work<24320 and calls['cloud_service']['calls']==['cloud_lfo_step']
print('Foreground worker only (excludes main/LCD caller frames)',work,' -> '.join(chain))
Path(sys.argv[2]).write_text(json.dumps(calls,indent=2)+'\n')
