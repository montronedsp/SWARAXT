# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Build a local test fixture from reviewed desktop bodies. Never ship this fixture."""
from pathlib import Path
import hashlib,sys
out=Path(sys.argv[1])
random=Path(sys.argv[2])
assert hashlib.sha256(random.read_bytes()).hexdigest()=='a7c88954ec523f72554a4a425595ed74ec979884a8c13b757cd94c42ca54d21f'
r=random.read_text()
a=Path('../../Source/Engine/SequenceState.h').read_text()
def extract(s,start,end):return s[s.index(start):s.index(end,s.index(start))]
(out/'desktop.hpp').write_text("""
#include <algorithm>
#include <array>
namespace juce {
using int64=int64_t;using uint64=uint64_t;
struct Random {int64 seed;int nextInt() noexcept;int nextInt(int) noexcept;};
template<class T> T jlimit(T lo,T hi,T n){return std::clamp(n,lo,hi);}
template<class T> void ignoreUnused(T){}
""" + '\n'.join(line for line in extract(r,'int Random::nextInt()','int Random::nextInt (Range<int>').splitlines()
               if 'jassert' not in line) + """
}
namespace swaraxt {
""" + extract(a,'struct SequencePayload','// Control-thread') + """
struct Ref {
SequenceSnapshot state;
template<class F> void revise(F f){f(state);}
""" + extract(a,'enum class Randomize','bool capture(')
+extract(a,'void setPitchMode(', 'void addListener(')+"};\n}\n")
