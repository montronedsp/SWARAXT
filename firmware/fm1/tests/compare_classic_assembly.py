# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Count PI32v2 disassembly rows on specified nonzero-resonance paths."""
from pathlib import Path
import re
import sys

def path(filename,kind):
    text=Path(filename).read_text()
    def rows(name):
        body=text.split('\n'+name+':\n',1)[1].split('\n\n',1)[0]
        return {int(m[1],16):m[2] for line in body.splitlines()
                if (m:=re.fullmatch(r'\s*([0-9a-f]+):[^\t]+\t(.*)',line))}
    code=rows('classic_step')
    edges={pc:int(match[1],16) for pc,line in code.items()
           if (match:=re.search(r'goto -?\d+ <classic_step\+.* : ([0-9a-f]+) >',line))}
    assert all(target in code for target in edges.values())
    if kind=='C':
        # Enter the pole loop, keep the same nonzero drive, continue
        # through all four relaxation updates, then commit on pass five.
        assert len(edges)==5
        entry,done,exact,zero,repeat=edges
        assert code[entry].startswith('goto ') and edges[entry]>exact
        assert edges[done]==edges[exact]>repeat and edges[repeat]==done
        assert zero<edges[zero]<repeat and '!= 0' in code[repeat]
        take={entry:[1],done:[0]*4+[1],exact:[0]*4,zero:[0]*5,repeat:[1]*5}
    else:
        assert len(edges)==7
        zero,normal,short,repeat,skip,without,join=edges
        assert edges[zero]==edges[join]>without and edges[short]>repeat
        assert edges[repeat]<short and '< 4' in code[repeat]
        assert edges[skip]>edges[short] and '!= 1' in code[normal]
        assert '!= 0' in code[short] and code[join].startswith('goto ')
        local=kind=='D-local'
        take={zero:[0],normal:[int(not local)],short:[1] if local else [0]*4,
              repeat:[] if local else [1,1,1,0],skip:[] if local else [1],without:[0],join:[1]}
    order=list(code)
    next_pc=dict(zip(order,order[1:]+[None]))
    pc=order[0]
    visits=[]
    while pc is not None:
        visits.append(code[pc])
        pc=edges[pc] if pc in edges and take[pc].pop(0) else next_pc[pc]
    assert not any(take.values())
    assert sum('call ' in v for v in visits)==1
    # Charge all three moving CVs equally, including all predicated rows.
    visits.extend(rows('advance_cv').values())
    print(kind,'expanded rows',len(visits),'multiply rows',sum('*' in v for v in visits))
    return len(visits)

baseline=path(sys.argv[1],'C')
for key in ('D-local','D-four'):
    count=path(sys.argv[2],key)
    assert count<baseline
    print(key,'%.1f%% fewer rows than five full evaluations'%(100*(1-count/baseline)))
print('Static paths per 2x circuit step. Counts include paired and predicated rows.')
print('C can also converge early. These counts do not measure interrupt time.')
