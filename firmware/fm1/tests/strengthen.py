# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate stronger tests beside the disposable upstream harness, never in the reference."""
from pathlib import Path
import re, subprocess, os, math
def run(*args,log=None):
    if log is None: subprocess.run(args,check=True)
    else:
        with (Path(os.environ['FM_ROOT'])/'evidence'/log).open('w') as f:
            subprocess.run(args,check=True,stdout=f,stderr=subprocess.STDOUT)
def replace(s,a,b):
    if s.count(a)!=1: raise ValueError(a)
    return s.replace(a,b)
factory=Path('../src/shruthi-1-master/shruthi/data/factory_data/factory_data.txt')
rows=[line.split('\t') for line in factory.read_text().splitlines() if line.startswith('patch\t')]
assert len(rows)==144 and all(len(r)==3 and re.fullmatch('[a-fA-F0-9]{184}',r[2]) for r in rows)
assert all(row[1].strip()=='user' for row in rows[128:])
Path('bank.txt').write_text(''.join('\t'.join(r)+'\n' for r in rows[:128]))
s=Path('test_voice.cc').read_text()
for a,b in [
(' && n < 128',''),('if (strncmp(line, "patch\\t", 6)) continue;', 'if (n>=128 || strncmp(line, "patch\\t", 6)) return 3;'),
('if (!tab) continue;', 'if (!tab || strlen(tab+1)!=185 || strspn(tab+1,"0123456789abcdefABCDEF")!=184) return 4;'),
('fclose(f);','if(ferror(f) || fclose(f) || n!=128) return 5;'),
('raws[k])) continue;', 'raws[k])) return 6;'),
('if (pid == 0) {','if (pid<0) return 7; if (pid == 0) { int closed=0, masked=0;'),
('audio_diff = 0;','{ closed++; for(int i=0;i<SH_BLOCK;i++)masked+=ro[i]!=mo[i]; audio_diff = 0; }'),
('_exit(0);','printf("CLOSED %d %d\\n",closed,masked); if(fflush(stdout))_exit(3); _exit(0);'),
('waitpid(pid, &st, 0);','if(waitpid(pid,&st,0)!=pid)return 8;'),
('return patches_diverged != 0;', 'return patches_diverged || runs_total!=512 || runs_exact!=512 || patches_exact!=128;')]:
    s=replace(s,a,b)
Path('hard.cc').write_text(s)
run('g++','-std=c++11','-O1','hard.cc','shruthi_core.o',*map(str,Path('ref').glob('*.o')),'-lm','-o','hard')
run('./hard','bank.txt',log='strict-voice.log')
logs=Path(os.environ['FM_ROOT'])/'evidence'
closed=re.findall(r'^CLOSED (\d+) (\d+)$',(logs/'strict-voice.log').read_text(),re.M)
assert len(closed)==512
print('512/512. Closed blocks and masked unequal samples:',sum(int(t[0]) for t in closed),sum(int(t[1]) for t in closed),flush=True)
for broken in [rows[:127],rows[:129],[['patch','bad','gg'*92]]+rows[1:128]]:
    Path('bad.txt').write_text(''.join('\t'.join(r)+'\n' for r in broken))
    assert subprocess.run(['./hard','bad.txt']).returncode in (3,4,5)
s=Path('test_exact.cc').read_text()
for what,vals in [('shapes',range(1,35)),('notes',range(128))]:
    s=re.sub(what+r'\[\] = \{[^}]+\}',what+'[] = {'+','.join(map(str,vals))+'}',s)
s=replace(s,'sh_random_seed(0x1234);','if((shape==3 && notes[ni]>=124) || (shape<=3 && notes[ni]<12))continue; sh_random_seed(0x1234);')
s=replace(s,'return bad_cases != 0;', 'return bad_cases || cases!=258720;')
Path('extended.cc').write_text(s)
run('g++','-std=c++11','-O2','-Wno-narrowing','extended.cc','shruthi_core.o','ref/ref_harness.o','ref/oscillator.o','ref/resources.o','ref/random.o','-lm','-o','extended')
run('./extended',log='extended.log')
s=Path('fe/fe_shruthi_host.c').read_text()
s=replace(s,'CHECK(fabs(cents) < 8.0,','printf("PITCH %.8f\\n",fabs(cents)); CHECK(fabs(cents)<1.0,')
s=replace(s,'CHECK(peak > 200,','unsigned clips=0; for(i=0;i<n_blk*CTL;i++)clips+=pcm[i]>32767||pcm[i]<-32768; printf("RANGE %s %u %u\\n",e->presets[j].name,clips,n_blk*CTL); CHECK(peak > 200,')
s=replace(s,'printf(failures ?',r'''
    uint32_t trials=0,clips2=0; int32_t worst2=0;
    for(w=0;w<24;w++)for(unsigned z=0;z<24;z++)for(o=0;o<7;o++)for(unsigned k=0;k<2;k++){
        int16_t ep[8]={w,z,k?127:0,0,k?110:17,o,127,127};
        start_t st[]={{0,36,0,0},{2,69,0,0},{4,96,0,0},{6,108,0,0}};
        int32_t peak=render(e,ep,st,4,40,9999,1,pcm,0);
        if(peak>worst2)worst2=peak;
        for(unsigned i=0;i<40*CTL;i++)clips2+=pcm[i]>32767||pcm[i]<-32768;
        trials++;
    }
    printf("Stress %u peak %d outside PCM16 %u / %u\n",trials,worst2,clips2,trials*40*CTL);
    CHECK(trials==8064 && worst2>0,"invalid coverage %u",trials);
    printf(failures ?''')
Path('fe/strong.c').write_text(s)
run('gcc','-g','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-std=c99','-I../src/Felucca-Engines-main/src','-Ife','-I.','fe/strong.c','-lm','-o','strong')
run('./strong',log='extended-adapter.log')
a=(logs/'extended-adapter.log').read_text()
v=sorted(float(x) for x in re.findall(r'PITCH ([0-9.]+)',a))
assert len(v)==33 and max(v)<1 and a.count('RANGE ')==12
print('p95 and worst cents',v[math.ceil(.95*len(v))-1],max(v))
print('\n'.join(l for l in a.splitlines() if l.startswith(('Stress','RANGE'))))
