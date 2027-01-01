# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the unchanged audio fixture in a detached experimental checkout."""
import os
from pathlib import Path
import platform
import re
import subprocess
import sys

repo = Path.cwd()
source = repo.parent / 'ps03-trial'
evidence = repo / 'build' / 'ps03-trial'
frozen = '9112af565ae9219e8bd0537e07e508caa9393742'
subprocess.run(['git', 'worktree', 'add', '--detach', source, frozen], check=True)
subprocess.run(['git', '-c', 'url.https://github.com/.insteadOf=git://github.com/',
                'submodule', 'update', '--init', '--recursive'], cwd=source, check=True)

path = source / 'Source/Engine/Filter/Circuit/Ir3109BoardCore.h'
original = path.read_text()
driver = source / 'Tests/AudioRegression/AudioRegressionTestsMain.cpp'
driver.write_bytes(driver.read_bytes().replace(
    b'    for (const auto& scenario : scenarios)\n    {\n        SwaraXtAudioProcessor proc;',
    b'    for (const auto& scenario : scenarios)\n    {\n        if (std::string(scenario.name) != "Test G filter high resonance") continue;\n        SwaraXtAudioProcessor proc;'))
guard = '#if defined(_MSC_VER) && !defined(_DEBUG)'
assert original.count(guard) == 2

def instrument(text):
    marker = '        return static_cast<float>(lastOutput_);'
    assert text.count(marker) == 1
    return '#include <cstdio>\n' + text.replace(marker,'''        static int tick = 0;
        if (tick++ < 24000)
        {
            static auto* f = std::fopen("trace.bin", "wb");
            const double values[] = {input, cutoffTarget_, resonanceTarget_, vcaTarget_,
                cutoffCv_, resonanceCv_, vcaCv_, poles_[0].tptGain(), mixer, compensation,
                biasCurrent, estimate, filtered, coupled, vca, iv, output, lastOutput_,
                poles_[0].integrator(), poles_[1].integrator(), poles_[2].integrator(),
                poles_[3].integrator(), poles_[0].output(), poles_[1].output(),
                poles_[2].output(), poles_[3].output()};
            std::fwrite(values, sizeof(values), 1, f);
        }
''' + marker)

preset = 'mac-release' if sys.platform == 'darwin' else 'linux-release'
build = source / 'build' / preset
options = ['-DCMAKE_OSX_ARCHITECTURES=' + platform.machine()] if sys.platform == 'darwin' else []
subprocess.run(['cmake', '--preset', preset, '-B', build, *options,
                '-DSWARAXT_JUCE_DIR=' + str(repo / '.cache/JUCE'), '-DSWARA_BUILD_TESTS=ON',
                '-DSWARA_BUILD_STANDALONE=OFF', '-DSWARA_BUILD_SKIN_EDITOR=OFF',
                '-DSWARAXT_SHARE_TEST_JUCE=ON', '-DSWARAXT_SHARE_TEST_PRODUCTION=ON'],
               cwd=source, check=True)
cases = {'stock': original}
if preset == 'linux-release':
    cases['exp2'] = original.replace(guard, '#if 1')
else:
    # Header-wide diagnostic. The eventual fix must use local scopes.
    cases['no-contract'] = '#pragma clang fp contract(off)\n' + original
    cases['exp2-no-contract'] = cases['no-contract'].replace(guard, '#if 1')

for name, text in cases.items():
    path.write_bytes(instrument(text).encode())
    out = evidence / name
    out.mkdir(parents=True)
    subprocess.run(['cmake', '--build', build, '--parallel', '3',
                    '--target', 'SwaraXTAudioParityTests'], check=True)
    exe, = (build / 'Tests').rglob('SwaraXTAudioParityTests')
    run = subprocess.run([exe], cwd=out, env=dict(os.environ, SWARA_CURRENT_REFERENCE_DIR=str(out)),
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300)
    (out / 'run.log').write_bytes(run.stdout)
    print(name, flush=True)
    print(run.stdout.decode(errors='replace'), flush=True)
    assert run.returncode == 1 and run.stdout.count(b'FAIL: Test G filter high resonance') == 1
    assert run.stdout.count(b'FAIL:') == 1
    assert re.search(rb'GOLDEN classic Test G.*samples=44100 hash=[a-f0-9]{16}', run.stdout)
    assert (out / 'trace.bin').stat().st_size == 24000 * 26 * 8
