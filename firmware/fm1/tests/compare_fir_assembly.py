# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Count disassembled operation rows for these two known fixed-trip FIRs only."""
import re
from pathlib import Path
import sys

def count(path, repeats):
    src=Path(path).read_text().split('\nfractional:\n',1)[1].split('\n\n',1)[0]
    ops={int(m[1],16):m[2] for line in src.splitlines()
         if (m:=re.fullmatch(r'\s*([0-9a-f]+):[^\t]+\t(.*)',line))}
    assert not any('call ' in v for v in ops.values())
    loops=[(int(m[1],16),addr) for addr,line in ops.items()
           if (m:=re.search(r'goto -\d+ <fractional\+.* : ([0-9a-f]+) >',line))]
    assert len(loops)==len(repeats) and sum('goto ' in v for v in ops.values())==len(loops)
    assert all(lo in ops and lo<hi for lo,hi in loops)
    assert all(a[1]<b[0] for a,b in zip(loops,loops[1:]))
    visits=sum(([addr]*(1+sum(n-1 for (lo,hi),n in zip(loops,repeats) if lo<=addr<=hi))
                for addr in ops),[])
    mul=sum('*' in ops[a] for a in visits)
    print(Path(path).parent.parent.name, 'static operation rows',len(ops),'loop trips',repeats,
          'expanded rows',len(visits),'multiply rows',mul)
    return len(visits)

b=count(sys.argv[1],[32,16,8])
c=count(sys.argv[2],[5,5])
print('FIR only, reduction %.1f%% in expanded disassembly rows. These include paired operations, not hardware cycles.'%(100*(b-c)/b))
