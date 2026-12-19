# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Extract just the selected SWARA tables from the pinned CMake ROM materialization."""
from pathlib import Path
import hashlib
import re
import sys

def checked(path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f"Unreviewed source at {path}")
    return data.decode()

source = checked(Path(sys.argv[1]) / 'generated/shruthi_rom_resources.cc',
                 'f7e2c692312cb1d4192ef1ad53f5b8f5cec6eedf75e18f9853400a68cd082538')
extensions = checked(Path(__file__).resolve().parents[3] / 'Source/Engine/ShruthiPort/include_first/shruthi/rom_resource_extensions.h',
                     '6a25599d930bae6ed638775dcb81f325a709181c4d2b1acbb159d13d7d0b0fe5')
out = ['// Copyright 2009, 2014 Emilie Gillet. SPDX-License-Identifier: GPL-3.0-or-later']
def emit(name, count=257, bits=8):
    text = re.search(r'\b' + name + r'\[\] PROGMEM = \{([^}]+)\};', source)[1].strip()
    if text in ('SWARAXT_AVR_ENVELOPE_ROM_WORDS','SWARAXT_AVR_VOWEL_ROM_BYTES'):
        text = extensions.replace('\\\n',' ').split('#define '+text,1)[1].splitlines()[0]
        # SWARA's ROM window also includes out-of-domain reads. ADSR has 7-bit fields.
        text = ','.join(text.split(',')[:count])
    text = re.sub(r'static_cast<prog_uint8_t>\((-?\d+)\)',lambda m:str(int(m[1])&255),text)
    values = [int(x) for x in text.split(',') if x.strip()]
    if len(values) != count or min(values)<0 or max(values)>=2**bits:
        raise ValueError(name)
    out.append(f'static const uint{bits}_t {name}[{count}] = {{')
    for i in range(0,count,16):
        out.append('    '+', '.join(map(str,values[i:i+16]))+',')
    out.append('};')

emit('lut_res_oscillator_increments',97,16)
emit('lut_res_env_portamento_increments',128,16)
emit('wav_res_env_expo')
emit('wav_res_sine')
for zone in range(6):
    emit(f'wav_res_bandlimited_saw_{zone}')
Path(sys.argv[2]).write_text('\n'.join(out)+'\n')

if len(sys.argv)>3:
    out=out[:1]
    emit('lut_res_fm_frequency_ratios',25,16)
    emit('wav_res_waves',16383)
    emit('wav_res_wavetables',324)
    emit('wav_res_distortion',256)
    for name in ('sine','square'):
        emit('wav_res_formant_'+name,256)
    emit('wav_res_vowel_data',256)
    for zone in range(6):
        emit(f'wav_res_bandlimited_square_{zone}')
    for zone in (0,3,4,5):
        emit(f'wav_res_bandlimited_triangle_{zone}')
    table=source.split('const prog_uint8_t* const waveform_table[] = {')[1].split('};')[0]
    names=[s.strip() for s in table.split(',') if s.strip()][:24]
    if len(names)!=24 or names[23]!='wav_res_sine':
        raise ValueError('Waveform bank')
    out.append('static const uint8_t* const waveform_table[]={'+','.join(names)+'};')
    Path(sys.argv[3]).write_text('\n'.join(out)+'\n')

if len(sys.argv)>4:
    out=out[:1]
    emit('lut_res_lfo_increments',128,16)
    Path(sys.argv[4]).write_text('\n'.join(out)+'\n')
