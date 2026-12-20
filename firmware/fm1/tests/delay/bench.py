# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
from probe import *
import subprocess as sp,csv
os.sched_setaffinity(0,{min(os.sched_getaffinity(0))})
with open(ev/'host.csv','w') as f:
    c=csv.writer(f);c.writerow(['program','edit','engine','segment','median_ns','p95_ns','p99_ns','max_ns','blocks'])
    for p,edit in [(0,0),(6,0),(6,1),(8,0),(8,1),(14,0)]:
        out={'live':[],'dly':[]}
        for it in range(4):
            for tag in (['live','dly'] if it%2==0 else ['dly','live']):
                run=sp.run([work/('bench-'+tag),str(p),str(edit),work/('bench-'+tag+'.pcm')],check=True,capture_output=True)
                out[tag].append(np.fromstring(run.stdout.replace(b'\n',b','),sep=',').reshape((-1,3)))
            if not p:assert (work/'bench-live.pcm').read_bytes()==(work/'bench-dly.pcm').read_bytes()
        for tag in out:
            a=np.vstack(out[tag]);assert a.shape==(6000,3)
            for i,name in enumerate(['audio','worker','sum']):
                q=np.percentile(a[:,i],[50,95,99,100])
                c.writerow([p,edit,tag,name,*q,len(a)])
                if i==0:print('host',p,edit,tag,'median audio ns',q[0])
