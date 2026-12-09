#!/usr/bin/env python3
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
# Isolated fake-HOME fault injection; never uses the caller's install paths.
import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tarfile
import tempfile

parser = argparse.ArgumentParser(description='Exercise the installer in an isolated HOME')
parser.add_argument('installer', type=pathlib.Path)
parser.add_argument('--upgrade', nargs=2, type=pathlib.Path, metavar=('PREVIOUS_ARCHIVE', 'CURRENT_ARCHIVE'))
args = parser.parse_args()
root=pathlib.Path(tempfile.mkdtemp(prefix='swara-installer-contracts-'))
script=args.installer.resolve();rows=[]
shim='''#!/usr/bin/python3
import json,os,sys,pathlib,subprocess,signal
name=pathlib.Path(sys.argv[0]).name;a=sys.argv[1:];fault=os.environ.get('FAULT','')
if name=='curl':
    url=a[-1]
    tag = os.environ.get('FIXTURE_TAG', 'v1.2.3')
    base = 'https://github.com/montronedsp/SWARAXT/releases'
    download = f'{base}/download/{tag}'
    archive = f'SwaraXT-Linux-x86_64-{tag}.tar.gz'
    if url == f'{base}/latest':
        print(f'{base}/tag/{tag}', end=''); sys.exit(0)
    if url == f'https://api.github.com/repos/montronedsp/SWARAXT/releases/tags/{tag}':
        assets = [] if fault == 'missing-checksum' else [
            {'name': archive, 'digest': 'sha256:' + os.environ['SHA']}]
        print(json.dumps({'assets': assets})); sys.exit(0)
    if '-o' not in a:
        sys.exit(22)
    p = pathlib.Path(a[a.index('-o') + 1])
    if url == f'{download}/{archive}':
        p.write_bytes(pathlib.Path(os.environ['ASSET']).read_bytes()); sys.exit(0)
    # Checksum manifests: prefer SHA256SUMS-v*.txt, then legacy checksums-v*.txt.
    if url not in (f'{download}/SHA256SUMS-{tag}.txt', f'{download}/checksums-{tag}.txt'):
        sys.exit(22)
    if fault in ['missing-checksum','api-fallback']:sys.exit(22)
    if fault=='legacy-only' and 'SHA256SUMS-' in url:sys.exit(22)
    digest=('0'*64 if fault=='checksum' else os.environ['SHA'])
    p.write_text(digest+'  '+archive+'\\n');sys.exit(0)
src,dest=a[-2:]
if name=='chmod' and fault=='chmod-stage':sys.exit(1)
if name=='rm' and fault=='cleanup-backup' and any(v.endswith('.backup') for v in a):sys.exit(1)
if name=='cp' and ((fault=='stage-copy' and dest.endswith('.vst3.stage')) or (fault=='standalone-copy' and 'swara-xt.stage' in dest)):sys.exit(1)
if name=='mv':
    if fault=='backup' and dest.endswith('.vst3.backup'):sys.exit(1)
    if fault=='standalone-backup' and dest.endswith('swara-xt.backup'):sys.exit(1)
    if fault in ['publish','rollback'] and src.endswith('.vst3.stage'):sys.exit(1)
    if fault=='rollback' and src.endswith('.vst3.backup'):sys.exit(1)
    if fault=='standalone-publish' and src.endswith('swara-xt.stage'):sys.exit(1)
    if fault=='interrupt' and dest.endswith('.vst3.backup'):
        r=subprocess.call(['/bin/mv',*a]);os.kill(os.getppid(),signal.SIGKILL);sys.exit(r)
sys.exit(subprocess.call(['/bin/'+name,*a]))
'''
for case in ['fresh','upgrade','checksum','missing-checksum','api-fallback','legacy-only','corrupt','missing-vst','missing-standalone','stage-copy','standalone-copy','backup','publish','rollback','standalone-publish','interrupt','repeat','chmod-stage','standalone-backup','cleanup-backup','stale-backup']:
    test=pathlib.Path(tempfile.mkdtemp(prefix=case+'-',dir=root));home=test/'home';home.mkdir();release=test/'payload/Swara XT';vst=release/'VST3/Swara XT.vst3';st=release/'Standalone/Swara XT'
    if case!='missing-vst':vst.mkdir(parents=True);(vst/'plugin.so').write_text('new-vst')
    if case!='missing-standalone':st.parent.mkdir(parents=True);st.write_text('new-standalone')
    asset=test/'asset.tar.gz'
    if case=='corrupt':
        asset.write_bytes(b'not-a-valid-tar-gz')
    else:
        with tarfile.open(asset,'w:gz') as t:t.add(release,arcname='Swara XT')
    oldv=home/'.vst3/Swara XT.vst3';olds=home/'.local/bin/swara-xt'
    if case!='fresh':oldv.mkdir(parents=True);(oldv/'plugin.so').write_text('old-vst');olds.parent.mkdir(parents=True);olds.write_text('old-standalone')
    if case=='stale-backup':
        backup=pathlib.Path(str(oldv)+'.backup');backup.mkdir();(backup/'plugin.so').write_text('old-vst')
    bin=test/'bin';bin.mkdir()
    for name in ['curl','cp','mv','chmod','rm']:(bin/name).write_text(shim);(bin/name).chmod(0o755)
    downloads=test/'downloads';downloads.mkdir()
    hashes=lambda:{str(p.relative_to(home)):hashlib.sha256(p.read_bytes()).hexdigest() for p in home.rglob('*') if p.is_file()}
    before_hashes=hashes()
    env=dict(os.environ,TMPDIR=str(downloads),HOME=str(home),PATH=str(bin)+':/usr/bin:/bin',ASSET=str(asset),SHA=hashlib.sha256(asset.read_bytes()).hexdigest(),FAULT=case,
             FIXTURE_TAG='v1.2.3' if case in ('legacy-only', 'api-fallback') else 'v1.4.2')
    result=subprocess.run(['bash',str(script)],env=env,capture_output=True,text=True);log=result.stdout+result.stderr
    oldcopies=lambda:[str(p.relative_to(home)) for p in home.rglob('plugin.so') if p.read_text()=='old-vst']
    before=oldcopies();again=None
    if case in ['interrupt','rollback','repeat']:
        env['FAULT']='';r=subprocess.run(['bash',str(script)],env=env,capture_output=True,text=True);again=r.returncode;log+='\nSECOND INVOCATION\n'+r.stdout+r.stderr
    preserved=oldcopies()
    ok=True
    if case in ['fresh','upgrade','repeat','legacy-only','api-fallback']:ok=result.returncode==0 and (oldv/'plugin.so').read_text()=='new-vst'
    elif case in ['interrupt','rollback']:ok=bool(before) and bool(preserved)
    elif case in ['checksum','missing-checksum','corrupt','missing-vst','missing-standalone','stage-copy','standalone-copy','backup','publish','standalone-publish','chmod-stage','standalone-backup','cleanup-backup','stale-backup']:ok=result.returncode!=0 and bool(preserved)
    # Every failure must retain both components, not only the VST bundle.
    if case not in ['fresh','upgrade','repeat','legacy-only','api-fallback']:
        ok=ok and any(p.is_file() and p.read_text()=='old-standalone' for p in home.rglob('swara-xt*'))
    if case!='interrupt':
        ok=ok and not any(downloads.iterdir()) and not (home/'.swara-xt-install.lock').exists()
        ok=ok and not any(p.name.endswith('.stage') for p in home.rglob('*'))
    (test/'execution.log').write_text(log)
    rows.append(dict(beforeHashes=before_hashes,afterHashes=hashes(),case=case,exit=result.returncode,secondExit=again,oldCopiesBeforeRepeat=before,oldCopiesFinal=preserved,pass_=ok,fixture=str(test)))

def run_archive_upgrade(previous, current):
    test = root / 'published-archive-upgrade'
    home = test / 'home'
    downloads = test / 'downloads'
    shim_bin = test / 'bin'
    for folder in (home, downloads, shim_bin):
        folder.mkdir(parents=True)
    curl = shim_bin / 'curl'
    curl.write_text(shim)
    curl.chmod(0o755)
    plugin = 'Swara XT.vst3/Contents/'
    members = {
        'VST3/' + plugin + 'x86_64-linux/Swara XT.so': '.vst3/' + plugin + 'x86_64-linux/Swara XT.so',
        'VST3/' + plugin + 'Resources/moduleinfo.json': '.vst3/' + plugin + 'Resources/moduleinfo.json',
        'Standalone/Swara XT': '.local/bin/swara-xt',
    }
    for case, tag, archive in (('archive-fresh', 'v1.4.1', previous),
                               ('archive-upgrade', 'v1.4.2', current),
                               ('archive-repeat', 'v1.4.2', current)):
        if archive.name != f'SwaraXT-Linux-x86_64-{tag}.tar.gz':
            raise ValueError(f'Unexpected archive filename: {archive.name}')
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        env = dict(os.environ, HOME=str(home), TMPDIR=str(downloads),
                   PATH=f'{shim_bin}:/usr/bin:/bin', ASSET=str(archive.resolve()),
                   SHA=digest, FIXTURE_TAG=tag, FAULT='')
        result = subprocess.run(['bash', str(script)], env=env, capture_output=True, text=True)
        (test / f'{case}.log').write_text(result.stdout + result.stderr)
        with tarfile.open(archive, 'r:gz') as package:
            verified = all((home / dest).is_file()
                           and (home / dest).read_bytes() == package.extractfile('Swara XT/' + member).read()
                           for member, dest in members.items())
        ok = (result.returncode == 0 and verified
              and f'SWARA XT {tag[1:]} installed successfully.' in result.stdout
              and 'Checksum verified.' in result.stdout
              and os.access(home / '.local/bin/swara-xt', os.X_OK)
              and not any(downloads.iterdir())
              and not any(p.name.endswith(('.stage', '.backup', '-install.lock')) for p in home.rglob('*')))
        rows.append(dict(case=case, tag=tag, archiveSha256=digest, exit=result.returncode,
                         fixture=str(test), pass_=ok))
        if not ok:
            break


if args.upgrade and all(row['pass_'] for row in rows):
    run_archive_upgrade(*args.upgrade)
print(json.dumps(rows,indent=2));sys.exit(any(not r['pass_'] for r in rows))
