# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the release's actual program states into a bounded FM-1 ROM bank."""
import csv
import hashlib
import json
import math
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

base=Path(__file__).resolve().parents[3]/'Source/Plugin'
out=Path(sys.argv[1])
folder=out/'programs'
def checked(name,sha):
    raw=(base/name).read_bytes()
    if hashlib.sha256(raw).hexdigest()!=sha:
        raise ValueError(name)
    return raw.decode()

native=checked('PluginProcessor.cpp','e5d6850094e1d498d34d2a6aab1eccb5d1c91d574bec5b413a2bee31e8d633c7')
shruthi=checked('ShruthiFactoryPresetData.h','2a93c9275a071f1859a4fd99770ccf99bfcfdb50cd5f88aebe2f5405bf56e152')
extra=checked('ApvtsFactoryPresetData.h','d12f7fd7a6c2c999c21f4011d570acdc86363e158606ebc2332b5de8d9490cd8')
names=re.findall(r'"([^"]+)"',native.split('const char* nativeNames[] = {')[1].split('};')[0])
names+=re.findall(r'^    \{\n        "([^"]+)',shruthi,re.M)
names+=re.findall(r'^    \{\n        "([^"]+)',extra,re.M)
assert len(names)==len(set(names))==57
assert (folder/'names.tsv').read_text().splitlines()==[f'{i}\t{name}' for i,name in enumerate(names)]
data=[]
for i,name in enumerate(names):
    root=ET.parse(folder/f'{i}.xml').getroot()
    assert root.get('currentProgram')==str(i) and root.get('presetKind')=='factory'
    assert root.get('presetName')==name and root.get('stateVersion')=='4'
    p={e.get('id'):float(e.get('value')) for e in root.findall('PARAM')}
    seq=root.find('SEQUENCE')
    assert seq.get('length')=='16' and seq.get('rotation')=='0' and seq.get('grooveTemplate')=='0'
    assert seq.get('arpPattern')=='1' and seq.get('pitchMode')=='0'
    # Decoded cells must be the same as the F05 INIT pattern.
    assert [(int(e.get('index')),int(e.get('dataA')),int(e.get('dataB'))) for e in seq]==[
        (j,a,b) for j,(a,b) in enumerate([(176,112),(176,208),(188,80),(188,208),
        (176,127),(176,223),(188,95),(60,95),(176,124),(176,220),(188,92),(188,220),
        (176,116),(48,84),(188,116),(60,84)])]
    assert p['filter.model']==p['dsp.route']==p['seq.swing']==0
    assert len(p)==len(root.findall('PARAM'))==96
    assert p['synthesis.hd']==1 and p['dsp.fx']==p['mix.postMixer']==p['perf.portamento']==p['perf.legato']==0
    assert p['dsp.param1']==64 and p['dsp.param2']==0
    assert p['seq.mode']==int(i==8) and p['arp.direction']==int(i==8) and p['arp.octaves']==1+int(i==8)
    assert p['seq.gate']==50 and p['arp.pattern']==1 and p['arp.gate']==7 and p['seq.tempo']==120
    assert math.isclose(p['master.level'],.85,abs_tol=1e-6)
    data.append([name,p])
identity=hashlib.sha256(json.dumps(data,sort_keys=True).encode()).hexdigest()
if identity!='93d4697f4e8794e85ba3e48b034d77c13220d7c011cdf531ca28384ea2f2380f':
    raise ValueError('factory state mismatch')
(out/'factory.json').write_text(json.dumps(data,sort_keys=True,indent=2)+'\n')

def init(v):
    if isinstance(v,list):return '{'+','.join(map(init,v))+'}'
    if isinstance(v,str):return json.dumps(v)
    assert int(v)==v
    return str(int(v))
def group(p,base,fields):
    return [p[base+'.'+k] for k in fields.split()]
def pack(name,p):
    assert 0<len(name)<=16 and name.isascii()
    code=max(0,min(127,127+12*math.log2(p['filter_cutoff']/20000)))
    coarse=math.floor(code+.5)
    delta=code-coarse
    fine=0 if abs(delta)<.002 else round(512*delta)
    tracking=round(100*p['filter_key_tracking'])-50
    resonance=math.floor(p['filter_resonance']*63+.5)
    def osc(key):return [p['osc1.'+key],p['osc2.'+key]]
    envs=[group(p,f'env{i}','attack decay sustain release') for i in [2,1]]
    lfos=[group(p,f'lfo{i}','waveform rate attack retrigger sync division') for i in [1,2]]
    rows=[group(p,f'mod.row{i}','amount source destination') for i in range(1,13)]
    assert all(not a for a,s,d in rows if s in (10,11))
    label=re.sub('[^A-Z0-9 -]','',name.upper())[:10].rstrip()
    sound=[[label],osc('shape'),osc('parameter'),osc('range'),p['osc2.option'],p['osc1.option'],
           *group(p,'mix','balance sub noise subShape'),15,0,2*coarse,resonance,
           *envs,lfos,rows,p['filter.shruthi_env'],p['filter.shruthi_lfo']]
    return [name,sound,[fine,tracking,0]]
bank=[pack(*entry) for entry in data]
(out/'factory_bank.h').write_text('''// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// SWARA XT 1.4.2, including Mutable Instruments Shruthi presets. See factory.csv.
#pragma once
enum { FACTORY_COUNT=57 };
typedef struct { const char *title; Sound sound; Tone tone; } Factory;
static const Factory programs[FACTORY_COUNT]={
'''+',\n'.join(map(init,bank))+'\n};\n')
authors=re.findall(r'^    \{\n        "[^"]+",\n        "([^"]*)"',shruthi+extra,re.M)
assert len(authors)==46
with (out/'factory.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['slot','source','preset','credited_author','save_label','cutoff_hz','key_tracking_percent','cutoff_code','trim_cv_q8'])
    for i,((name,p),(_,s,t)) in enumerate(zip(data,bank)):
        w.writerow([i+1,'SWARA XT' if i<11 else 'Shruthi' if i<51 else 'SWARA XT extra',name,
                    'MontroneDSP' if i<11 else authors[i-11],s[0][0],p['filter_cutoff'],t[1]+50,s[12]//2,t[0]])
print('PASS 57 release programs x 96 parameters, ordered names and all three source banks. State SHA256',identity)
