# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Post-link audit of actual PI32v2 code, independently of the host build."""
from pathlib import Path
import hashlib
import sys
fx="--fx" in sys.argv
instrument=fx or "--instrument" in sys.argv
factory=instrument or "--factory" in sys.argv
song=factory or "--song" in sys.argv
motion=song or "--mod" in sys.argv
fourth=motion or "--classic-d" in sys.argv
third=fourth or "--classic-c" in sys.argv
second=third or "--classic-b" in sys.argv
classic=second or "--classic" in sys.argv
dual=classic or "--dual" in sys.argv
import re

build=Path('build')
table=(build/'dinghy.map').read_text()
dis=(build/'dinghy.dis').read_text()
assert 'ELF32-pi32v2' in table
assert not [x for x in table.splitlines() if '*UND*' in x and len(x.split())>3]
assert not re.search(r'\b(?:malloc|calloc|realloc|free|printf|__\w*(?:divdi3|moddi3|sf3|df3))\b',table)
if dual:
    assert 'dual_render' in table and 'dual_reset' in table and 'engineE' in table
    assert not re.search(r'__cxa|__cxx|_GLOBAL__|init_array|\.ctors|\bicall\b',table+dis)
assert ('dual_render' if dual else 'sw_raw.wave') in table and 'firmware/src/swara.c' in table
assert 'bowzee' not in table.lower()
assert 'SWARA FM PLATFORM TEST' not in (build/'dinghy.bin').read_bytes().decode('latin1')
irq=dis.split('\nfm1_alnk0_irq:\n',1)[1]
irq=re.split(r'\n[\w.]+:\n',irq,maxsplit=1)[0]
calls=set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',irq))
expected={'uac_render_start','clock_quarter','app_tick','aux_sine','uac_tap'}
if dual:expected.update(['dual_render','dual_reset','memset','memcpy'])
if classic:
    expected.remove('dual_render')
    expected.update(['dual_block','trim_sample','classic_step','fractional'])
    assert 'cv_gain' in table and 'odd_phase' in table
    assert 'dual_render' in dis.split('\ndual_block:\n',1)[1].split('\n\n',1)[0]
if song:
    expected.update(['play_pulse','apply_player'])
    seq=dis.split('\nplay_pulse:\n',1)[1].split('\n\n',1)[0]
    assert set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',seq))=={'dual_random_byte','apply_player','memcpy'}
    assert 'sp += -12' in seq
    copies=re.findall(r'r2 = (\d+)\n[^\n]*\n[^\n]*call[^\n]*<memcpy ',seq)
    assert copies==['74','32'],copies
    for func in ['dual_random_byte','apply_player']:
        body=dis.split('\n'+func+':\n',1)[1].split('\n\n',1)[0]
        assert not re.search(r'\b(?:call|icall|fadd|fsub|fdiv|fmul)\b',body)
    print('PASS integer sequencer pulse, 12 B frame, 74+32 B step latch, random read and control assignment')
    assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',seq)
if fx:
    expected.update(['fx_reset','fx_boundary','fx_native'])
    for func,allowed in [('fx_native',set()),('fx_boundary',{'fx_reset','memcpy'}),('fx_reset',set())]:
        # Inspect the complete function extent, including branches after jump tables.
        match=re.search(r'^([0-9a-f]+) .* F .text\s+([0-9a-f]+) '+func+r'$',table,re.M)
        assert match,func
        start,length=(int(x,16) for x in match.groups())
        body='\n'.join(row for row in dis.splitlines() if re.match(r'^ [a-f0-9]+:',row)
                       and start<=int(row.split(':')[0],16)<start+length)
        assert body and not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',body)
        assert set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',body))==allowed,func
    assert 'fx_fold' in table and 'fx_tap_delay_duration' in table and 'fx_pitch_ratio' in table
    print('PASS PI32v2 FX dispatch, integer DAC, resident board ROM and bounded direct calls')
assert calls==expected,calls
assert not re.search(r"r[0-9]+_r[0-9]+ [+-]?= .*\*",dis)
assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',irq)
if second:
    match=re.search(r'^([0-9a-f]+) .*\.pool\s+([0-9a-f]+) hot$',table,re.M)
    assert match and int(match[2],16)==231912 and 0x1c20000<=int(match[1],16)
    assert int(match[1],16)+int(match[2],16)<=0x1c74000
    assert int(re.search(r'^([0-9a-f]+) .* _pool_end$',table,re.M)[1],16)<=0x1c74000
    kernels=[('classic_step',{'advance_cv'}),('advance_cv',set()),('fractional',set())]
    if factory:
        # PI32v2 inlines the fractional CV advance into the filter in F06.
        assert '\nadvance_cv:\n' not in dis
        kernels=[('classic_step',set()),('fractional',set())]
    for func,allowed in kernels:
        body=dis.split('\n'+func+':\n',1)[1].split('\n\n',1)[0]
        assert set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',body))==allowed
        assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b|<(?:ota1|ota234|odd_phase|feedback_curve|vca_curve|cv_gain) ',body)
    print("PASS Classic lookup pool location, FIR and circuit call graph, no flash lookup references in kernels")
if motion:
    control=dis.split('\n_ZN4fm026Motion7control',1)[1].split('\n\n',1)[0]
    assert 'RenderNaiveByte' in control and 'ProcessModulationMatrix' in control
    assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',control)
    print('PASS integer modulation and SWARA matrix called from the control renderer')
if fourth:
    match=re.search(r'^([0-9a-f]+) .*\.pool\s+([0-9a-f]+) preview$',table,re.M)
    assert match and int(match[2],16)==65548 and 0x1c20000<=int(match[1],16)
    assert int(match[1],16)+int(match[2],16)<=0x1c74000
    print("PASS 65,548 B packed preview curves in pool")
if third:
    assert ' first_note' in table and ' trip_note' in table
    assert ' hot' in table and ' board' in table
    fir=dis.split('\nfractional:\n',1)[1].split('\n\n',1)[0]
    assert len(re.findall(r'!= 5\) goto -',fir))==2
    assert 'sp += -92' in fir
    print('PASS two five-stage tail loops, first-note and trip latches, 92 B FIR local frame')
frame=176 if fx else 156 if factory else 168 if song else 136 if third else 132 if second else 112 if classic else 80 if dual else 32
assert re.search(r'\bsp \+= -%d\b'%frame,irq)
print("PI32v2 app has no named unresolved symbols, heap or floating helpers")
print("ISR direct calls",sorted(calls),f", {frame} B local frame in addition to saved registers and callees")
for name,expected in [('_ustack_lo',0x1c74100),('_ustack_top',0x1c7a000),('_sstack_lo',0x1c7a100),
                      ('_sstack_top',0x1c7c000),('_guard0',0x1c74000),('_guard1',0x1c7a000)]:
    assert int(re.search(r'^(\w+) .* '+name+r'$',table,re.M)[1],16)==expected
print('User/interrupt stack reserves 24320/7936 bytes with two 256-byte guard bands. Hardware high-water unknown.')
for file in ['dinghy.bin','loader/ota.bin','SWARA-FM-FX-F08.fwsc' if fx else 'SWARA-FM-INSTRUMENT-F07-R1.fwsc' if instrument else 'SWARA-FM-FACTORY-F06.fwsc' if factory else 'SWARA-FM-PATTERN-F05.fwsc' if song else 'SWARA-FM-MOD-F04.fwsc' if motion else 'SWARA-FM-CLASSIC-F03-D.fwsc' if fourth else 'SWARA-FM-CLASSIC-F03-C.fwsc' if third else 'SWARA-FM-CLASSIC-F03-B.fwsc' if second else 'SWARA-FM-CLASSIC-F03-A.fwsc' if classic else 'SWARA-FM-DUAL-F02.fwsc' if dual else 'SWARA-FM-SAW-F01-D.fwsc']:
    data=(build/file).read_bytes()
    print(file,len(data),hashlib.sha256(data).hexdigest())
