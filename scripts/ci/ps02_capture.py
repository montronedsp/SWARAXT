# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""One-off PS02 evidence capture. Current golden checks remain enabled."""
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys

targets = (
    'SwaraXTAudioParityTests', 'SwaraXTDspFxIntegratedExactParityTests',
    'SwaraXTClassicDcBaselineTests', 'SwaraXTClassicDcBypassDifferential',
    'SwaraXTHostSrcExactParityTests', 'SwaraXTDspFxNativeExactParityTests',
    'SwaraXTClassicMatrixCapture',
)
root = Path(__file__).resolve().parent
def run(which, build, evidence, extra=()):
    out = evidence / which
    out.mkdir(parents=True, exist_ok=True)
    results = {}
    for name in targets + tuple(extra):
        dest = out / name
        dest.mkdir(exist_ok=False)
        suffix = '.exe' if os.name == 'nt' else ''
        exe, = (build / 'Tests').rglob(name+suffix)
        args = [str(exe)]
        if name == 'SwaraXTClassicMatrixCapture':
            args.append(str(dest / 'matrix.bin'))
        env = dict(os.environ, SWARA_CURRENT_REFERENCE_DIR=str(dest))
        proc = subprocess.run(args, cwd=dest, env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=300)
        (dest / 'run.log').write_bytes(proc.stdout)
        results[name] = dict(exit=proc.returncode, exe=hashlib.sha256(exe.read_bytes()).hexdigest())
        print(which, name, proc.returncode, flush=True)
        if proc.returncode and (which == 'A' or name not in targets[:4] or proc.returncode != 1):
            print(proc.stdout.decode(errors='replace')[-2000:])
            raise RuntimeError(f'{which} {name} unexpected failure')
    (out / 'results.json').write_text(json.dumps(results,indent=2))
    (out / 'build.txt').write_text('\n'.join(line for line in (build / 'CMakeCache.txt').read_text().splitlines()
        if line.startswith(('CMAKE_CXX_', 'CMAKE_BUILD_TYPE:', 'CMAKE_OSX_', 'CMAKE_GENERATOR', 'SWARAXT_'))))
    return results

if __name__ == '__main__':
    if len(sys.argv) > 1:
        which = sys.argv[1]
        run(which, root/which, root/'evidence', ('SwaraXTIR3109BoardTests', 'SwaraXTIR3109SolverTests',
                                                'SwaraXTFilterQualityOwnershipTests'))
        sys.exit(0)
    repo = Path.cwd()
    evidence = repo/'build'/'ps02-data'
    evidence.mkdir(parents=True, exist_ok=True)
    base = '1f41bfebcbfe8b05c9dfb93ecccbe14a0d112d01'
    other = repo.parent/'ps02-original'
    subprocess.run(['git','worktree','add','--detach',other,base],check=True)
    subprocess.run(['git','-c','url.https://github.com/.insteadOf=git://github.com/',
                    'submodule','update','--init','--recursive'],cwd=other,check=True)
    for which, source in [('A',other), ('B',repo)]:
        build = source/'build'/'ps02'
        opts = ['-DCMAKE_OSX_ARCHITECTURES='+platform.machine()] if sys.platform == 'darwin' else []
        if os.name == 'nt':
            opts += ['-T','host=x64,version=14.44.35207',
                     '-DCMAKE_PROJECT_INCLUDE='+str(source/'scripts/ci/project.cmake')]
        subprocess.run(['cmake','--preset',os.environ['PRESET'],'-B',build,*opts,
                        '-DSWARAXT_JUCE_DIR='+str(repo/'.cache/JUCE'),'-DSWARA_BUILD_TESTS=ON',
                        '-DSWARA_BUILD_STANDALONE=OFF','-DSWARA_BUILD_SKIN_EDITOR=OFF',
                        '-DSWARAXT_SHARE_TEST_JUCE=ON','-DSWARAXT_SHARE_TEST_PRODUCTION=ON'],cwd=source,check=True)
        subprocess.run(['cmake','--build',build,'--config','Release','--parallel','2','--target',*targets],check=True)
        run(which,build,evidence)
        (evidence/which/'source.txt').write_bytes(subprocess.check_output(['git','rev-parse','HEAD'],cwd=source))
    for name in targets:
        a,b = (evidence/which/name for which in 'AB')
        for path in a.glob('input-*.json'):
            if path.read_bytes() != (b/path.name).read_bytes():
                raise RuntimeError('Stimulus mismatch: '+str(path))
        if {p.name for p in a.glob('*.f32')} != {p.name for p in b.glob('*.f32')}:
            raise RuntimeError('Capture inventory mismatch: '+name)
        print(name, 'changed PCM rows', sum(p.read_bytes() != (b/p.name).read_bytes() for p in a.glob('*.f32')))
        if name in targets[4:6] and (a/'run.log').read_bytes() != (b/'run.log').read_bytes():
            raise RuntimeError('Unexpected unaffected path difference: '+name)
