# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check exact board words and matched cost for alternate libm evaluations."""
from pathlib import Path
import hashlib
import statistics
import subprocess
import sys
import urllib.request

base = Path.cwd()
probe = Path(__file__).parent
script = (probe / 'ps03_float_probe.py').read_text()
scope = {'__file__':str(probe / 'ps03_float_probe.py')}
exec(compile(script[:script.index("if sys.platform == 'darwin':")], scope['__file__'], 'exec'), scope)
core = scope['core0']
pole = scope['pole0']
trial_root = scope['build']
url = ('https://raw.githubusercontent.com/Cactus-proj/core-math/'
       'bb39e4faf9e252851802041f5516eebf0e2da3ad/src/binary64/tanh/tanh.c')
kernel = urllib.request.urlopen(url,timeout=60).read()
assert hashlib.sha256(kernel).hexdigest() == '03fa32b1b5f9c81b8fb49b5620e1503e82bafa72ce84a5dabd706cc2901cfa44'
file = trial_root/'tanh.c'
file.write_bytes(kernel)
obj = trial_root/'tanh.o'
subprocess.run(['cc','-O3','-frounding-math','-ffp-contract=off','-DCORE_MATH_SUPPORT_ERRNO','-c',file,'-o',obj],check=True)
# The library is linked into just this diagnostic executable.
patched = script[:script.index("if sys.platform == 'darwin':")].replace(
    "str(fixture), '-o', str(exe)", "str(fixture), str(build/'tanh.o'), '-o', str(exe)")
exec(compile(patched, scope['__file__'], 'exec'), scope)
sources={}
for name,op in [('stock','std::tanh'),('wider','probeWide'),('coremath','cr_tanh'),('sinh-cosh','probeSinhCosh'),('sinh-sqrt','probeSinhSqrt'),('sinh-fused-sqrt','probeSinhFusedSqrt')]:
    fn = """
extern "C" double cr_tanh(double);
namespace swaraxt {
inline double probeWide(double x) noexcept {
    return static_cast<double>(std::tanh(static_cast<long double>(x)));
}
inline double probeSinhCosh(double x) noexcept {
    if (!std::isfinite(x) || std::abs(x) >= 20.0) return std::tanh(x);
    return std::sinh(x)/std::cosh(x);
}
inline double probeSinhSqrt(double x) noexcept {
    if (!std::isfinite(x) || std::abs(x) >= 20.0) return std::tanh(x);
    const double s = std::sinh(x);
    return s / std::sqrt(1.0 + s * s);
}
inline double probeSinhFusedSqrt(double x) noexcept {
    if (!std::isfinite(x) || std::abs(x) >= 20.0) return std::tanh(x);
    const double s = std::sinh(x);
    return s / std::sqrt(std::fma(s,s,1.0));
}
}
"""
    a=core.replace('std::tanh(feedbackArgument(output))',op+'(feedbackArgument(output))')
    b=pole.replace('std::tanh(differential / (2.0 * kOtaThermalVoltageVolts))',
                   op+'(differential / (2.0 * kOtaThermalVoltageVolts))')
    p=b.index('namespace swaraxt {')
    b=b[:p]+fn+b[p:]
    scope['replay'](name, a, b)
    path=trial_root/name
    out=path/'timing'
    out.mkdir()
    target=out/'Engine'/'Filter'/'Circuit'
    target.mkdir(parents=True)
    (target/'Ir3109BoardCore.h').write_bytes(a.encode())
    (target/'Ir3109Pole.h').write_bytes(b.encode())
    exe=out/'speed'
    subprocess.run(['c++','-O3','-DNDEBUG','-std=c++17',
                    '-DSWARAXT_ENABLE_IR3109_SOLVER_TESTS=1','-I'+str(out),
                    '-I'+str(base/'Source'), probe/'ps03_speed.cpp',obj,'-o',exe],check=True)
    sources[name]=exe
timings={name:[] for name in sources}
for passes in (list(sources), list(sources)[::-1])*3:
    for name in passes:
        raw = subprocess.check_output([sources[name],str(Path(sys.argv[1]).resolve())],text=True)
        timings[name].append(float(raw.split()[0]))
for name,values in timings.items():
    print(name,'median board tick ns',statistics.median(values), 'raw',values,flush=True)
