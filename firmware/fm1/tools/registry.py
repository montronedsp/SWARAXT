# SPDX-License-Identifier: GPL-3.0-or-later
"""Crosswalk against the approved desktop layout. Fail on missing or added IDs."""
from pathlib import Path
import re,csv
base=Path('../../Source/Plugin/SwaraXtParameterLayout')
ids=dict(re.findall(r'const char\* (\w+) = "([^"]+)"',base.with_suffix('.h').read_text()))
cpp=base.with_suffix('.cpp').read_text()
dims={}
for k,raw in re.findall(r'(?:intParam|floatParam)\(IDs::(\w+),\s*"[^"]+",\s*([^;]+?)\)\)\);',cpp):
    raw=raw.replace('static_cast<int>(shruthi::LFO_WAVEFORM_LAST) - 1','20').replace('static_cast<int>(shruthi::WAVEFORM_LAST) - 1','34')
    dims[k]=[s.strip().rstrip('f') for s in raw.split(',')][:3]
dims.update(filterCutoff=[10,20000,8000],postMixer=[-18,0,0],synthesisHd=[0,1,1],filterModel=[0,1,0],
            inputConditioning=[0,1,1],dspBoardRouting=[0,4,0],dspFxProgram=[0,16,0],dspFxParam1=[0,127,64],
            dspFxParam2=[0,63,0],seqMidiOut=[0,1,0],midiInputTuning=[0,2,0])
pages={
 'FX':'dspFxProgram dspFxParam1 dspFxParam2 dspFxProgram',
 'HOME':'filterCutoff filterResonance filterEnvDepth filterLfoDepth','OSC1':'osc1Shape osc1Param osc1Range osc1Option',
 'OSC2':'osc2Shape osc2Param osc2Range osc2Option','MIX':'mixBalance mixSub mixNoise mixSubShape',
 'FILTER':'filterCutoff filterResonance filterEnvDepth filterLfoDepth','VOICE':'postMixer filterKeyTracking perfGlide perfLegato',
 'ENV1':'env1Attack env1Decay env1Sustain env1Release','ENV2':'env2Attack env2Decay env2Sustain env2Release',
 'LFO1':'lfo1Wave lfo1Rate lfo1Attack lfo1Retrig','LFO2':'lfo2Wave lfo2Rate lfo2Attack lfo2Retrig',
 'TIMING':'lfo1Sync lfo1Division lfo2Sync lfo2Division','ARP':'arpDirection arpOctaves arpPattern arpGate',
 'CLOCK':'seqTempo patternLength arpGate seqSwing','PLAY':'playFixture seqGate patternRotation grooveTemplate',
 'MIDI':'midiChannel seqClockMode midiInputTuning','STEPS':'note event velocity controller'}
def controls(k):
    return ' / '.join(page+' K'+str(i+1) for page,keys in pages.items() for i,key in enumerate(keys.split()) if k==key)
assert set(ids)==set(dims),set(ids)^set(dims)
out=Path('docs/PARAMETER_MAPPING.csv')
with out.open('w') as f:
    w=csv.writer(f,lineterminator='\n')
    w.writerow(['schema','authority','id','min','max','default','panel','unit or conversion','status'])
    for k,i in ids.items():
        note={'master':'normalized 0.001 step, physical pot is separate','filterCutoff':'Hz, desktop log, UI approx 1/24 relative',
              'filterResonance':'normalized, display 1%','filterKeyTracking':'trim, display 1%','postMixer':'0.1 dB',
              'osc1Option':'operator ID','osc2Option':'detune code','seqTempo':'BPM, external lock','seqGate':'percent',
              'seqSwing':'groove amount','arpGate':'division index','midiChannel':'0 Omni','seqClockMode':'host replaced by external clock fixture',
              'synthesisHd':'original or HD, same compiled HdVoice'}.get(k,'one source code')
        if k in ('mixBalance','mixNoise','mixSub'):note='0..127 maps to internal value >> 1'
        state='offline fixture' if controls(k) else 'deferred'
        if k in ('filterModel','dspBoardRouting','inputConditioning'):state='fixed alias, no knob'
        if k.startswith('dspFx'):
            state='F08'
            note={'dspFxProgram':'K1 program 1..16, K4 off/on', 'dspFxParam1':'FX1 base x2',
                  'dspFxParam2':'FX2 base x4, Looper replay at 32'}[k]
        if k=='master':state='desktop only'
        if k=='synthesisHd':state='host comparison only'
        assert len(dims[k])==3 and all(re.fullmatch(r'-?\d+(\.\d+)?',str(x)) for x in dims[k])
        w.writerow([1,'APVTS',i,*dims[k],controls(k),note,state])
    for key,lo,hi,n in [('Source',0,31,2),('Dest',0,26,3),('Amount',-63,63,4)]:
        values=re.search('default'+key+r'\[12\] = \{(.*?)\}',cpp).group(1).split(',')
        assert len(values)==12
        for row,v in enumerate(values,1):
            w.writerow([1,'APVTS',f'mod.row{row}.'+('destination' if key=='Dest' else key.lower()),lo,hi,v.strip(),'MATRIX K'+str(n),'one code, slot via SELECT or K1','offline fixture'])
    for k,lo,hi,unit in [('patternLength',1,16,'steps'),('patternRotation',0,15,'steps'),('grooveTemplate',0,5,'template ID'),
                          ('pitchMode',0,3,'legacy / linear / scale / quantized CV'),('note',0,127,'MIDI'),
                          ('event',0,2,'gate and legato bits'),('velocity',0,112,'step 16, mask 0x70'),('controller',0,15,'low nibble')]:
        w.writerow([1,'pattern field',k,lo,hi,'per pattern',controls(k),unit,'offline fixture' if controls(k) else 'deferred'])
print(len(ids)+36,'APVTS entries + 8 pattern fields')
