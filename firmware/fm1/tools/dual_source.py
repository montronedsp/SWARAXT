# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Materialize the pinned integer oscillator kernel for a freestanding C++14 TU.

The pinned source stays read-only. Byte output cancels only the desktop
ToSample / ByteFromSample round trip. No algorithm is imported from a synth kit.
"""
import hashlib
from pathlib import Path
import re
import sys

base=Path(__file__).resolve().parents[3]/'Source/Engine/ShruthiPort/include_first'
dest=Path(sys.argv[1])
pins={
    'oscillator':'34fc9da06e201f0b4477151f1dc91826adbf42b577248b95f8740bbc91c8c0d6',
    'random':'40f66093ae481e5a0830703c681f691cbe9dbb258d15af266d8f7ba18af71539',
    'signed_byte':'89d3e9a4d61b7bf57080232730a1df6347ae0070a89e58507f41efc0dd6750ab',
}
def source(name):
    folder='avrlib' if name=='signed_byte' else 'avrlib_hd'
    data=(base/folder/(name+'.h')).read_bytes()
    if hashlib.sha256(data).hexdigest()!=pins[name]:
        raise ValueError(f'Unexpected SWARA source {name}')
    return data.decode()

def span(s,start,end):
    a=s.index(start)
    return s[a:s.index(end,a)]

def remove(s,start,end):
    return s.replace(span(s,start,end),'')

signed=source('signed_byte').split('#include <cstdint>')[1].replace('std::','')
rng=source('random')
rng=span(rng,'class Random {','  float next_float')+' private:\n  uint16_t lfsr_ = 0x21;\n};\n'
source_osc=source('oscillator')
osc=span(source_osc,'enum RealWaveShape','inline float PolyBlep')
osc+=span(source_osc,'inline void HdOscillator::RenderNaiveFull','}  // namespace avrlib_hd')
osc=remove(osc,'  void RenderNaive(','  void RenderNaiveFull(')
osc=remove(osc,'  void RenderHd(','  uint32_t phase()')
osc=remove(osc,'  uint32_t phase_for_tests()', ' private:')
osc=remove(osc,'    return static_cast<Sample>','  }\n').replace('static Sample ToSample(uint8_t byte) {\n  }',
                                                       'static Sample ToSample(uint8_t byte) { return byte; }')
osc=osc.replace('float* out','uint8_t* out').replace('out[i] = 0.0f;', 'out[i] = 128;')
# Two 16-bit factors. Even 65535 squared fits unsigned 32 bits.
osc=osc.replace('uint64_t product = static_cast<uint64_t>', 'uint32_t product = static_cast<uint32_t>')
osc=osc.replace('uint8_t* wavetable)', 'const uint8_t* wavetable)').replace(
    '  uint8_t* user_wavetable_', '  const uint8_t* user_wavetable_')
osc=osc.replace('  AVRLIB_HD_DISALLOW_COPY_AND_ASSIGN(HdOscillator);','')
header="""// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// SWARA XT avrlib_hd integer path, derived from the reviewed headers only.
#pragma once
#include <stdint.h>
namespace fm02 {
using Sample = uint8_t;
constexpr int kAudioBlockSize = 40;
"""
def write(name,text):
    if re.search(r'\b(float|double|uint64_t|std::|AVRLIB_HD_DISALLOW_COPY_AND_ASSIGN)\b',re.sub('//.*','',text)):
        raise ValueError(f'Non-freestanding content in {name}')
    (dest/name).write_text(text)
write('integer_osc.hpp',header+signed+rng+osc+'\n}\n')

# Keep the integer sub and transient stage bodies and their own state. The
# float APIs and research branches require desktop-only support.
pins.update({
    'sub_oscillator':'9774b47687c764647042dc9078760c2149f7004ab267e81f1f5f2d7410e376b0',
    'transient_generator':'81a845bdfc2656cc3aa1ad9a223157d12d08dd008e98d70f3c4dd97d3f9693dc',
    'voice':'bd0d3c7ffa99291dd5eaf7d5713106e2b602c192e55c46f296ed16e0eddef9eb',
})
ops=span(source('voice'),'enum MixOperator','// Classic SubOscillatorAlgorithm')
sub=span(source('sub_oscillator'),'enum SubOscWave','  // HD phase state')
sub=remove(sub,'  void Reset()', '  void RenderNaiveByte')
sub=remove(sub,'  void RenderNaive(', ' private:')+'};\n'
trans=span(source('transient_generator'),'enum TransientWave','  AVRLIB_HD_DISALLOW')
trans=remove(trans,'  void RenderNaive(', ' private:')
trans=remove(trans,'  float RenderOneHd','  static uint8_t MixU8')+'};\n'
write('integer_mix.hpp',header.split('using Sample')[0]+ops+sub+trans+'}\n')

# SwaraXtEngine gain conversion evaluated once on the host. Keep 17
# fractional bits so raw * linear fits comfortably in a signed word.
gain=[round(131072*10**(-i/200)) for i in range(181)]
write('trim_table.h','// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later\n'
      'static const int32_t sw_trim_q17[181]={'+','.join(map(str,gain))+'};\n')
