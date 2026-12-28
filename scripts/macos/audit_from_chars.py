# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Review known integer and floating-point conversion sites."""
from pathlib import Path
import collections
import re

root = Path(__file__).resolve().parents[2]
standard = collections.Counter()
portable = collections.Counter()
for path in (root / 'Source').rglob('*'):
    if path.suffix not in {'.h', '.hpp', '.cpp', '.cc', '.cxx', '.mm', '.inl'}:
        continue
    text = path.read_text()
    name = path.relative_to(root).as_posix()
    standard[name] += len(re.findall(r'std::from_chars\s*\(', text))
    portable[name] += len(re.findall(r'detail::realFromChars\s*\(', text))
assert +standard == {'Source/Tuning/TuningTable.cpp': 2, 'Source/Tuning/RealFromChars.h': 1}, +standard
assert +portable == {'Source/Tuning/TuningTable.cpp': 2, 'Source/Plugin/SwaraXtParameterLayout.cpp': 1}, +portable
tuning = (root / 'Source/Tuning/TuningTable.cpp').read_text()
assert 'long long& value' in tuning and 'long long denominator = 1;' in tuning
print('Three floating-point call sites use the wrapper. Both integer call sites retain std::from_chars.')
