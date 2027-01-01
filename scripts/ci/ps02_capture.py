# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Diagnostic-only build in a disposable copy. No changes to shipping sources."""
import os,subprocess,sys,shutil
from pathlib import Path
src=Path.cwd()
if len(sys.argv)>1:
    src=Path(sys.argv[1])
else:
    src=src.parent/'ps02-trace'
    subprocess.run(['git','worktree','add','--detach',src,'9112af565ae9219e8bd0537e07e508caa9393742'],check=True)
    subprocess.run(['git','-c','url.https://github.com/.insteadOf=git://github.com/',
                    'submodule','update','--init','--recursive'],cwd=src,check=True)
    if subprocess.check_output(['git','rev-parse','HEAD'],cwd=src).decode().strip()!='9112af565ae9219e8bd0537e07e508caa9393742':
        raise RuntimeError('source')
p=src/'Source/Engine/Filter/Circuit/Ir3109BoardCore.h'
s=p.read_text()
needle='        return static_cast<float>(lastOutput_);'
assert s.count(needle)==1
p.write_bytes(('#include <cstdio>\n'+s.replace('class Ir3109BoardCore {','inline bool recordTrace = false;\nclass Ir3109BoardCore {').replace(needle,'''        static int tick = 0;
        if (recordTrace && tick++ < 4096) {
            static auto* f = std::fopen("trace.bin", "wb");
            const double values[] = {input, cutoffTarget_, resonanceTarget_, vcaTarget_,
                cutoffCv_, resonanceCv_, vcaCv_, poles_[0].tptGain(), mixer, compensation,
                biasCurrent, estimate, filtered, coupled, vca, iv, output, lastOutput_,
                poles_[0].integrator(), poles_[1].integrator(), poles_[2].integrator(),
                poles_[3].integrator(), poles_[0].output(), poles_[1].output(),
                poles_[2].output(), poles_[3].output()};
            std::fwrite(values, sizeof(values), 1, f);
        }
''' + needle)).encode())
p=src/'Tests/AudioRegression/AudioRegressionTestsMain.cpp'
s=p.read_text()
needle='        SwaraXtAudioProcessor proc;\n        configureBasicPatch(proc,\n                            scenario.osc1,'
assert s.count(needle)==1
s=s.replace(needle,'        swaraxt::recordTrace = scenario.resonance == 0.82f;\n'+needle)
needle='        const auto m = measure(audio, kHostRate);'
assert s.count(needle)==1

p.write_bytes(s.encode())
if len(sys.argv)>1:sys.exit(0)
build=src/'build'/'mac-release'
out=Path.cwd()/'build'/'trace-data'
out.mkdir(parents=True,exist_ok=True)
subprocess.run(['cmake','--preset','mac-release','-DSWARA_BUILD_TESTS=ON','-DSWARA_BUILD_SKIN_EDITOR=OFF',
                '-DSWARA_BUILD_STANDALONE=OFF','-DSWARAXT_SHARE_TEST_JUCE=ON','-DSWARAXT_SHARE_TEST_PRODUCTION=ON',
                '-DSWARAXT_JUCE_DIR='+str(Path.cwd()/'.cache/JUCE')],cwd=src,check=True)
for mode in ['default','no-contract']:
    if mode=='no-contract':
        file=src/'Source/Engine/Filter/Circuit/Ir3109BoardCore.h'
        file.write_bytes(b'#pragma clang fp contract(off)\n'+file.read_bytes())
    subprocess.run(['cmake','--build',build,'--target','SwaraXTAudioParityTests','--parallel','3'],check=True)
    exe,=(build/'Tests').rglob('SwaraXTAudioParityTests')
    dest=out/mode
    dest.mkdir()
    run=subprocess.run([exe],cwd=dest,env=dict(os.environ,SWARA_CURRENT_REFERENCE_DIR=str(dest)),stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    (dest/'run.log').write_bytes(run.stdout)
    assert run.returncode==1 and run.stdout.count(b'FAIL: Test G filter high resonance')==1 and run.stdout.count(b'FAIL:')==7
    assert (dest/'trace.bin').stat().st_size==4096*26*8
