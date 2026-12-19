# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect local, non-device provenance. Do not copy SDK payloads or backup images."""
import os,subprocess,re,hashlib,zipfile,json,sys
from pathlib import Path
w=Path(os.environ['FM_ROOT'])
e=w/'evidence'
def git(repo,*args):
    return subprocess.check_output(['git','-C',repo,*args],text=True).strip()
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
pins={}
for name in ['bowzee','felucca','dinghy','obervave','mflasher']:
    r=w/'refs'/name
    pins[name]={'sha':git(r,'rev-parse','HEAD'),'tree':git(r,'rev-parse','HEAD^{tree}'),'url':git(r,'remote','get-url','origin'),
                'submodules':git(r,'submodule','status','--recursive').splitlines()}
assert pins['dinghy']['sha']=='db6625d25f5f94ae244c4f013251126c68649007'
assert pins['mflasher']['sha']=='8fbece7348d758ac284325eed455781675ac95ff'
assert pins['bowzee']['sha']=='119335b5a2a9601d7ed2cf91cfe99ad3e4e3a8c7'
assert pins['obervave']['sha']=='f90e541a7748b0922be3ff7a2c43deafe7660dbf'
assert pins['felucca']['sha']=='ac8cc0ef5da45fcea23f064bf811298aa485b03e'
assert git(w/'SWARAXT','branch','--show-current')=='FM1'
assert git(w/'SWARAXT','rev-parse','HEAD:Source')=='9074fc89fe54b4e940b059bfd0047de48d0e00be'
pins['swara']={'base':'3c9300fed91e7fbb50b305d61193d1eb8bb6f0e5','head':git(w/'SWARAXT','rev-parse','HEAD'),
    'source':git(w/'SWARAXT','rev-parse','HEAD:Source'),'submodules':git(w/'SWARAXT','submodule','status','--recursive').splitlines()}
pins['archives']={p.name:{'sha256':sha(p),'commit':zipfile.ZipFile(p).comment.decode()} for p in (w/'refs/bowzee/upstream').glob('*.zip')}
pins['sdk']={'tag':'AC79NN_SDK_V1.2.1_2023-12-13','commit':'d179b4484759423312073f5fbb232501aa491047'}
tc=Path(os.environ['JIELI_TOOLCHAIN'])
paths=[w/'toolchain/jieli.tar.xz',tc/'pi32v2/bin/clang',tc/'pi32v2/bin/ld',tc/'common/bin/objdump',tc/'common/bin/objcopy']
paths+=sorted(p for p in Path(os.environ['AC79_SDK']).rglob('*') if p.is_file())
pins['inputs']={str(p.relative_to(w)):sha(p) for p in paths}
pins['toolchain']=subprocess.check_output([tc/'pi32v2/bin/clang','--version'],text=True,stderr=subprocess.STDOUT).splitlines()
cat=w/'refs/docs/catalog.json'
j=json.loads(cat.read_text())
ident='FM-1_91401'
assert ident not in cat.read_text()
matches=[x['ident'] for x in j['firmwares']+j['reserved'] if x.get('ident') and re.fullmatch(x['ident'],ident)]
assert set(matches)=={r'FM-1_\d{3,8}'}, matches
pins['hub']={'source':'https://thefirmwarehub.com/catalog.json','attribution':'The Firmware Hub https://thefirmwarehub.com CC-BY-4.0','updated':j['updated'],'sha256':sha(cat),'local_test_id':ident,'literal_matches':0,'generic_patterns':len(matches),'specific_patterns':0,'reserved':False}
(e/'inputs.json').write_text(json.dumps(pins,indent=2)+'\n')
sizes={}
for name in ['dinghy','bowzee','felucca','f01c']:
    b=w/'out'/name/'build'
    n='dinghy' if name in ('dinghy','f01c') else 'felucca'
    app=b/(n+'.bin')
    for elf in [b/(n+'.elf'),b/'loader/loader.elf']:
        table=subprocess.check_output([tc/'common/bin/objdump','-h','-t',elf],text=True)
        elf.with_suffix('.map').write_text(table)
        assert not re.search(r'\*UND\*\s+[0-9A-Fa-f]+\s+[_a-zA-Z]|\b__(?:divdi3|udivdi3|moddi3|umoddi3|addsf3|mulsf3|divsf3|adddf3|muldf3|divdf3)\b',table),elf
    sizes[name]={f.name:{'bytes':f.stat().st_size,'sha256':sha(f)} for f in [app,b/'loader/ota.bin',b/(n+'.elf'),b/'loader/loader.elf',b/(n+'.dis')]}
    if name=='bowzee':
        for text in [b'SHRUTHI',b'SAW PAIR',b'FM BELL']: assert text in app.read_bytes(),text
    if name=='f01c':
        assert sha(b/'loader/ota.bin')==sha(w/'out/dinghy/build/loader/ota.bin')
        assert sha(next(b.glob('*.fwsc')))=='48be9ca2fe7ed08f95b64d2a3b7448419abd54ee599c321bd996ebac44750da5'
(e/'compiled.json').write_text(json.dumps(sizes,indent=2)+'\n')
print('PASS pins, hashes, source tree, identifier check, target symbol tables, stock OTA bytes and engine strings')
