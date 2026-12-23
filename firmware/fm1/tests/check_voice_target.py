# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Post-link audit of actual PI32v2 code, independently of the host build."""
from pathlib import Path
import hashlib
import sys
clouds="--clouds" in sys.argv
profile=sys.argv[sys.argv.index("--schedule")+1] if "--schedule" in sys.argv else None
schedule="rc" if profile=="rc-trace" else profile
variants={"base":21,"trace":22,"redraw":23,"service":24,"retry":25,"early":26,"match":27,"stage":28,"bank":29,"live":30,"dly":31,"modes":32,"startup":33,"rc":39,"rc-trace":40}
early=schedule in ('early','stage','bank','live','dly','modes','startup','rc')
traced=(early and profile!='rc') or schedule in ('trace','match')
if profile is not None:
    assert clouds and profile in variants
fx=clouds or "--fx" in sys.argv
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
if clouds:
    image=(build/'dinghy.bin').read_bytes()
    assert ('trace_peak' in table)==traced
    if not traced:
        assert not re.search(r'\btrace_\w+',table)
    if schedule:
        assert f'FM-1_914{variants[profile]}'.encode() in image
        # APP_VER is consumed only by the optional backup kit. Verify it in
        # the compiler invocations, and FELUCCA_ID in the actual app above.
        import json
        log=Path(sys.argv[sys.argv.index("--commands")+1])
        commands=[json.loads(line)[2] for line in log.read_text().splitlines()]
        app=[row for row in commands if 'firmware/src/swara.c' in row or 'firmware/src/dual.cpp' in row]
        assert len(app)==2
        for row in app:
            assert [v for v in row if v.startswith('-DAPP_VER=')]==[f'-DAPP_VER="{("1.0.0-rc.5" if schedule=="rc" else "0."+str(variants[profile]))}"']
            assert [v for v in row if v.startswith('-DFELUCCA_ID=')]==[f'-DFELUCCA_ID="FM-1_914{variants[profile]}"']
            assert '-DSWARA_F11=1' in row
            flags=[v for v in row if v.startswith('-DSWARA_SCHED_')]
            assert ('-DSWARA_F12=1' in row)==(schedule in ('match','stage','bank','live','dly','modes','startup','rc'))
            assert ('-DSWARA_F12_BANK=1' in row)==(schedule in ('bank','live','dly','modes','startup','rc'))
            assert ('-DSWARA_F12_LIVE=1' in row)==(schedule in ('live','dly','modes','startup','rc'))
            assert ('-DSWARA_F12_RC=1' in row)==(schedule=='rc')
            assert ('-DSWARA_F12_STARTUP=1' in row)==(schedule in ('startup','rc'))
            assert ('-DSWARA_F12_MODES=1' in row)==(schedule in ('modes','startup','rc'))
            assert ('-DSWARA_F12_DLY=1' in row)==(schedule in ('dly','modes','startup','rc'))
            expected_flags=['-DSWARA_SCHED_TRACE=1'] if traced else []
            if early:
                expected_flags.extend(f'-DSWARA_SCHED_{x}=1' for x in ('REDRAW','SERVICE','EARLY'))
            elif not traced and schedule!='base':
                expected_flags.append(f'-DSWARA_SCHED_{schedule.upper()}=1')
            assert flags==expected_flags
assert not [x for x in table.splitlines() if '*UND*' in x and len(x.split())>3]
assert not re.search(r'\b(?:malloc|calloc|realloc|free|printf|__\w*(?:muldi3|divdi3|moddi3|ashldi3|ashrdi3|lshrdi3|sf3|df3))\b',table)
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
    pulse_frame=20 if clouds else 12
    assert re.search(r'\bsp \+= -%d\b'%pulse_frame,seq)
    # In F10 the first call also moves the saved score pointer to r1.
    copies=re.findall(r'r2 = (\d+)\n(?:[^\n]*\b(?:r[01]|r1_r0) = [^\n]*\n){1,2}[^\n]*call[^\n]*<memcpy ',seq)
    assert seq.count('<memcpy ')==2
    assert copies==['74','32'],copies
    for func in ['dual_random_byte','apply_player']:
        body=dis.split('\n'+func+':\n',1)[1].split('\n\n',1)[0]
        assert not re.search(r'\b(?:call|icall|fadd|fsub|fdiv|fmul)\b',body)
    print(f'PASS integer sequencer pulse, {pulse_frame} B frame, 74+32 B step latch, random read and control assignment')
    assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',seq)
if fx:
    if schedule in ('live','dly','modes','startup','rc'):
        # The ramp and reset inline into the IRQ. Only Fine owns delay memory.
        expected.update(['fx_boundary','fine_output'])
        kernels=[('fx_boundary',{'memcpy'}),('fine_output',set())]
        assert not re.search(r' (?:fx_native|fx_code|fx_dac|fine_select|fine_request|fine_slots|fine_live|envelope_turns)$',table,re.M)
        assert re.search(r'\.data\s+0000005c fx$',table,re.M)
        if schedule in ('dly','modes','startup','rc'):
            if schedule in ('modes','startup','rc'):
                for symbol,size in [('delay_legacy',1),('delay_slots',2),('delay_request',1)]:
                    assert re.search(r'\.bss\s+%08x %s$'%(size,symbol),table,re.M),symbol
            expected.add('fine_begin')
            kernels=[('fx_boundary',{'memcpy','fine_begin'}),('fine_output',{'memcpy'}),('fine_begin',set())]
            # One ring for mutually exclusive Fine programs. Prove the pool
            # allocations are disjoint, including the LCD and live Clouds.
            blocks=[]
            for name,size in [('fine_bus',99404),('hot',125416),('preview',65548),
                              ('cloud_low',11286),('cv_px',30720)]+([('store_workspace',8192)] if schedule=='rc' else []):
                m=re.search(r'^([0-9a-f]+) .+ \.pool\s+([0-9a-f]+) '+name+'$',table,re.M)
                assert m and int(m[2],16)==size,name
                lo=int(m[1],16)
                assert 0x1c20000<=lo and lo+size<=0x1c74000
                assert all(hi<=lo or start>=lo+size for start,hi in blocks),name
                blocks.append((lo,lo+size))
            start=dis.split('\nfine_begin:\n',1)[1].split('\n\n',1)[0]
            assert ' != 60)' in start and ' = 2620 ' in start and ' = 31168 ' in start
            print('PASS 49664 delay words, disjoint pool, 60-byte reset and bounded legacy clear')
        else:
            assert re.search(r'\.bss\s+00000a10 fine_bus$',table,re.M)
    else:
        expected.update(['fx_reset','fx_boundary','fx_native'])
        boundary={'fx_reset','memcpy'}
        kernels=[('fx_native',set()),('fx_boundary',boundary),('fx_reset',set())]
        if clouds:
            expected.update(['fine_begin','fine_output'])
            boundary.add('fine_begin')
            kernels.extend([('fine_begin',set()),('fine_output',set())])
            assert re.search(r'\.bss\s+00000a10 fine_bus$',table,re.M)
    for func,allowed in kernels:
        # Inspect the complete function extent, including branches after jump tables.
        match=re.search(r'^([0-9a-f]+) .* F .text\s+([0-9a-f]+) '+func+r'$',table,re.M)
        assert match,func
        start,length=(int(x,16) for x in match.groups())
        body='\n'.join(row for row in dis.splitlines() if re.match(r'^ [a-f0-9]+:',row)
                       and start<=int(row.split(':')[0],16)<start+length)
        assert body and not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',body)
        assert set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',body))==allowed,func
    assert 'fx_fold' in table and 'fx_tap_delay_duration' in table and 'fx_pitch_ratio' in table
    print('PASS PI32v2 Fine-only FX, 92 B control state and no Orig delay' if schedule in ('live','dly','modes','startup','rc') else
          'PASS PI32v2 FX dispatch, integer DAC, resident board ROM and bounded direct calls')
if clouds:
    expected.add('cloud_render')
    # Retain the F10 A/B guard inventory. All trial builds keep the three
    # Classic stage probes. The trace adds one fault-only TIMER4 site here.
    for symbol in ('peak_ticks','missed','filter_trip','trip_note','cloud_peak','cloud_span',
                   'cloud_trip','cloud_trip_ticks','cloud_posted','cloud_done','cloud_busy',
                   'profile_fir','profile_circuit','trip_share'):
        assert re.search(r'\.bss\s+00000004 '+symbol+r'$',table,re.M),symbol
    if profile=='rc':
        # The trace-free allocation uses r0 for two reads instead of r12.
        assert irq.count(' = 67588 ')==10
        for reg,reads in ((0,2),(3,1),(4,2),(12,3)):
            assert f'r{reg} = 67588 ' in irq and irq.count(f' = [r{reg}+0]')==reads
    elif profile=='rc-trace':
        # RC5 diagnostics retain all eight TIMER4 reads. Inspect the
        # register assignment independently from the standard profile.
        assert irq.count(' = 67588 ')==8
        for reg,reads in ((3,1),(4,3),(14,4)):
            assert f'r{reg} = 67588 ' in irq and irq.count(f' = [r{reg}+0]')==reads
    elif schedule in ('dly','modes','startup','rc'):
        # The compiler reuses r4 on entry and rematerializes the TIMER4
        # address in r12 on converging paths. Check the actual reads too.
        # 91432 has one fewer address materialization, still eight reads.
        assert irq.count(' = 67588 ')==(8 if schedule in ('modes','startup','rc') else 9)
        assert irq.count(' = [r3+0]')==1
        assert irq.count(' = [r4+0]')==2 and irq.count(' = [r12+0]')==5
        assert 'r3 = 67588 ' in irq and 'r3 = [r3+0]' in irq
    else:
        assert irq.count(' = 67588 ')==7+(traced)
    # The pinned backend tests elapsed >> 8 against 375 (96,000 ticks).
    assert ' < 375)' in irq and ' = 139320 ' in irq
    print('PASS Classic probes, ISR guard, overrun and wet telemetry')
    for name,frame0,edges in [('cloud_render',24 if profile=='rc-trace' else 20,set()),('cloud_service',60,{'cloud_lfo_step'}),('cloud_lfo_step',16,set())]:
        body=dis.split('\n'+name+':\n',1)[1].split('\n\n',1)[0]
        assert set(re.findall(r'\bcall\s+[^\n<]*<(\w+) ',body))==edges
        assert 'sp += -%d'%frame0 in body
        assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',body)
        print(name,'local bytes',frame0,'calls',sorted(edges))
    assert re.search(r'\.bss\s+0000b058 cloud_delay$',table,re.M)
    assert int(re.search(r'^([0-9a-f]+) .* _bss_end$',table,re.M)[1],16)<=0x1c20000
    assert all(n not in table for n in ('cloud_up','cloud_down','cloud_send_taps','cloud_return_taps'))
    assert re.search(r'\.pool\s+00002c16 cloud_low$',table,re.M)
    worker=dis.split('\ncloud_service:\n',1)[1].split('\n\n',1)[0]
    assert worker.count(' = 67588 ')==3+(traced)
    assert all('<'+n+' ' in worker for n in ('cloud_delay','cloud_low','native_pole'))
    assert not re.search(r'<cloud_(?:up|down) ',worker)
    # Conditional PI32 calls print their destination on the closing brace.
    # Verify the exact additional foreground sites for each isolated trial.
    sites={"service":("cv_begin","cv_text","cv_blit"),"retry":("usb_start",)}.get(schedule,())
    if early:
        sites=("cv_begin","cv_text","cv_blit","yield_wet")
    for site in sites:
        assert dis.split('\n'+site+':\n',1)[1].split('\n\n',1)[0].count('<cloud_service ')==1
    assert len(re.findall(r'\bcall [^\n<]*<cloud_service ',dis))==2+(schedule=='service' or early)
    assert len(re.findall(r'\bcall -?\d+\n\s*} <cloud_service ',dis))==2+len(sites)-(schedule=='service' or early)
    assert dis.count('<cloud_service ')==4+len(sites)
    assert '<cloud_service ' in dis.split('\nlcd_sync:\n',1)[1].split('\n\n',1)[0]
    assert not re.search(r'<cloud_(?:service|lfo_step|delay|low) ',irq)
    print('PASS 44.1 kHz Clouds, 22572 words plus four-bit residuals, no SRC, integer-only return')
if schedule in ('startup','rc'):
    expected.add('startup_render')
    body=dis.split('\nstartup_render:\n',1)[1].split('\n\n',1)[0]
    assert not re.search(r'\b(?:call|icall|fadd|fsub|fdiv|fmul)\b',body)
    assert 'startup_rom' not in body and 'startup_rom' not in irq
    assert re.search(r'\.bss\s+00001024 startup_audio$',table,re.M)
    assert re.search(r'\.text\s+0001819c startup_rom$',table,re.M)
    assert irq.index('<uac_tap ')<irq.index('<startup_render ')<irq.rindex(' <<= 7')
    assert irq.count(' = 327748 ')==1 # PB5 input, direction, digital enable (read-only)
    print('PASS startup 98,716-byte ROM, 2,048 samples in resident FIFO, DAC only after USB tap')
assert calls==expected,calls
# Only reviewed native signed MACs and unsigned phase products are
# allowed. Match the linked symbols by address, including local labels.
wide=r'r\d+_r\d+ [+-]?= [^\n]*\*'
if clouds:
    from collections import Counter
    symbols=[(int(a,16),int(a,16)+int(z,16),n) for a,z,n in
             re.findall(r'^([0-9a-f]+) .+ F \.text\s+([0-9a-f]+) (\S+)$',table,re.M)]
    pairs=Counter()
    for line in dis.splitlines():
        if not re.search(wide,line):continue
        address=int(line.split(':',1)[0],16)
        name,=[n for lo,hi,n in symbols if lo<=address<hi]
        op=re.search(r'r\d+_r\d+ (\+?=) r\d+ \* r\d+ \(([su])\)',line)
        assert op and op.groups() in [("=", "u"),("+=", "s")],line
        pairs[name,op[2]]+=1
    inventory={('classic_step','s'):17,('fine_output','s'):9,
                   ('cloud_service','s'):23,('cloud_render','s'):2,
                   ('fm1_alnk0_irq','s'):13 if schedule in ('live','dly','modes','startup','rc') else 14,('fm1_alnk0_irq','u'):2 if schedule in ('dly','modes','startup','rc') else 3}
    if schedule not in ('live','dly','modes','startup','rc'):inventory['fx_native','s']=9
    assert pairs==inventory,pairs
    print('PASS native signed MAC and unsigned phase multiply inventory',dict(pairs))
else:
    assert not re.search(wide,dis)
assert not re.search(r'\b(?:fadd|fsub|fdiv|fmul|icall)\b',irq)
if second:
    match=re.search(r'^([0-9a-f]+) .*\.pool\s+([0-9a-f]+) hot$',table,re.M)
    assert match and int(match[2],16)==(125416 if schedule in ("dly","modes","startup","rc") else 231912) and 0x1c20000<=int(match[1],16)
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
frame=196 if profile=="rc-trace" else 204 if schedule in ("dly","modes","startup","rc") else 212 if traced else 204 if clouds else 176 if fx else 156 if factory else 168 if song else 136 if third else 132 if second else 112 if classic else 80 if dual else 32
assert re.search(r'\bsp \+= -%d\b'%frame,irq)
print("PI32v2 app has no named unresolved symbols, heap or floating helpers")
print("ISR direct calls",sorted(calls),f", {frame} B local frame in addition to saved registers and callees")
for name,expected in [('_ustack_lo',0x1c74100),('_ustack_top',0x1c7a000),('_sstack_lo',0x1c7a100),
                      ('_sstack_top',0x1c7c000),('_guard0',0x1c74000),('_guard1',0x1c7a000)]:
    assert int(re.search(r'^(\w+) .* '+name+r'$',table,re.M)[1],16)==expected
print('User/interrupt stack reserves 24320/7936 bytes with two 256-byte guard bands. Hardware high-water unknown.')
for file in ['dinghy.bin','loader/ota.bin','SWARA-XT-FM1-1.0.0-rc.5'+('-diagnostics' if traced else '')+'.fwsc' if schedule=='rc' else f'SWARA-FM-F{12 if early or schedule=="match" else 11}-{schedule}.fwsc' if schedule else 'SWARA-FM-MIDI-F10.fwsc' if clouds else 'SWARA-FM-FX-F08.fwsc' if fx else 'SWARA-FM-INSTRUMENT-F07-R1.fwsc' if instrument else 'SWARA-FM-FACTORY-F06.fwsc' if factory else 'SWARA-FM-PATTERN-F05.fwsc' if song else 'SWARA-FM-MOD-F04.fwsc' if motion else 'SWARA-FM-CLASSIC-F03-D.fwsc' if fourth else 'SWARA-FM-CLASSIC-F03-C.fwsc' if third else 'SWARA-FM-CLASSIC-F03-B.fwsc' if second else 'SWARA-FM-CLASSIC-F03-A.fwsc' if classic else 'SWARA-FM-DUAL-F02.fwsc' if dual else 'SWARA-FM-SAW-F01-D.fwsc']:
    data=(build/file).read_bytes()
    print(file,len(data),hashlib.sha256(data).hexdigest())
