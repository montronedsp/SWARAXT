# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Materialize only the released arp masks and signed groove weights."""
import hashlib
from pathlib import Path
import re
import sys

rom=Path(sys.argv[1])/'generated/shruthi_rom_resources.cc'
clock=Path(__file__).resolve().parents[3]/'Source/Engine/GrooveClock.h'
def checked(path,digest):
    data=path.read_bytes()
    if hashlib.sha256(data).hexdigest()!=digest:
        raise ValueError(path)
    return data.decode()
text=checked(rom,'f7e2c692312cb1d4192ef1ad53f5b8f5cec6eedf75e18f9853400a68cd082538')
timeline=checked(clock,'0d51db2565ccb4da82521a83cef3ec8334c5580a77cabda1d62dd30e841c0181')
def table(name,n):
    raw=text.split('lut_res_'+name+'[] PROGMEM = {',1)[1].split('};',1)[0]
    values=[int(i) for i in re.sub(r'static_cast<prog_uint16_t>\((-?\d+)\)',r'\1',raw).split(',') if i.strip()]
    assert len(values)==n
    return values
masks=table('arpeggiator_patterns',15)
grooves=[table('groove_'+name,16) for name in ['swing','shuffle','push','lag','human','monkey']]
assert [v for row in grooves for v in row]==[int(s) for s in re.findall(r'-?\d+',timeline.split('kLut[6][16] = {')[1].split('};')[0])]
def row(values):
    return '{'+','.join(map(str,values))+'}'
Path(sys.argv[2]).write_text('// Copyright 2009, 2014 Emilie Gillet. SPDX-License-Identifier: GPL-3.0-or-later\n'
    +'static const uint16_t arp_bits[15]='+row(masks)+';\n'
    +'static const int8_t feel[6][16]={\n'+',\n'.join(map(row,grooves))+'};\n')
