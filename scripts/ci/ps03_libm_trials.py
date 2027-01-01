# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Test standard-library formulations of the same symmetric transfer."""
import contextlib
import io
import itertools
from pathlib import Path

# Use the same board replay, and keep only its definitions.
src = (Path(__file__).parent / 'ps03_float_probe.py').read_text()
scope = {'__file__':str(Path(__file__).parent / 'ps03_float_probe.py')}
exec(compile(src[:src.index("if sys.platform == 'darwin':")], scope['__file__'], 'exec'), scope)
core = scope['core0']
pole = scope['pole0']
replay = scope['replay']
argument = 'std::tanh(differential / (2.0 * kOtaThermalVoltageVolts))'
feedback = 'std::tanh(feedbackArgument(output))'
helper = """
namespace swaraxt {
inline double positiveExpm1Tanh(double x) noexcept
{
    const double a = std::abs(x);
    if (a >= 20.0) return std::copysign(1.0, x);
    const double p = std::expm1(2.0 * a);
    return std::copysign(p / (p + 2.0), x);
}
inline double negativeExpm1Tanh(double x) noexcept
{
    const double p = -std::expm1(-2.0 * std::abs(x));
    return std::copysign(p / (2.0 - p), x);
}
inline double wideExpm1Tanh(double x) noexcept
{
    const long double p = -std::expm1(-2.0L * static_cast<long double>(std::abs(x)));
    return std::copysign(static_cast<double>(p / (2.0L - p)), x);
}
inline double sinhCoshTanh(double x) noexcept
{
    if (std::abs(x) >= 20.0) return std::copysign(1.0, x);
    return std::sinh(x) / std::cosh(x);
}
inline double doubleExpm1QuotientWide(double x) noexcept
{
    const long double p = static_cast<long double>(std::expm1(-2.0 * std::abs(x)));
    return std::copysign(static_cast<double>(-p / (2.0L + p)), x);
}
inline double wideTanh(double x) noexcept
{
    return static_cast<double>(std::tanh(static_cast<long double>(x)));
}
}
"""
position = pole.index('namespace swaraxt {')
pole = pole[:position]+helper+pole[position:]
functions = ('std::tanh', 'positiveExpm1Tanh', 'negativeExpm1Tanh',
             'doubleExpm1QuotientWide', 'sinhCoshTanh', 'wideExpm1Tanh','wideTanh')
for f, p in itertools.product(functions, repeat=2):
    key = 'stock' if (f,p)==('std::tanh','std::tanh') else f.replace('std::','')+'-'+p.replace('std::','')
    buffer=io.StringIO()
    with contextlib.redirect_stdout(buffer):
        replay(key,core.replace(feedback,feedback.replace('std::tanh',f)),
              pole.replace(argument,argument.replace('std::tanh',p)))
    line=buffer.getvalue().strip()
    if 'Win True' in line or key=='stock': print(line,flush=True)
