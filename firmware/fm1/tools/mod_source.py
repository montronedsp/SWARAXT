# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Materialize SWARA's integer control renderers without the desktop float path."""
from pathlib import Path
import hashlib
import sys

base = Path(__file__).resolve().parents[3] / 'Source/Engine/ShruthiPort/include_first/avrlib_hd'

def read(name, sha):
    raw = (base / (name + '.h')).read_bytes()
    if hashlib.sha256(raw).hexdigest() != sha:
        raise ValueError(name)
    return raw.decode()

def part(text, begin, end):
    return text[text.index(begin):text.index(end, text.index(begin))]

e = read('envelope', 'faf496813b3cf3bf9e83d8d30af83cb39dcff9654b85f1e6c75acb63c837ff54')
l = read('lfo', '18570bb7af1cca4336b75d1b2e43217c5601565ccea9b4f392cdd763eae3ef7a')
m = read('mod_matrix', '532980e97de31e5ac74464ede4b9f5b463aede22b4acd8db318c4d67b122413d')
v = read('voice', 'bd0d3c7ffa99291dd5eaf7d5713106e2b602c192e55c46f296ed16e0eddef9eb')
# Keep the row loop verbatim, including zero checks before wheel scaling.
rows = part(v, '  void ProcessModulationMatrix(', '    cutoff_matrix_delta_')
rows = rows.replace('HdVoicePatch', 'ModPatch')
data = [
    '// SWARA XT faithful control path. Copyright 2026 MontroneDSP.',
    '// SWARA XT avrlib_hd, faithful to Shruthi by Emilie Gillet. SPDX-License-Identifier: GPL-3.0-or-later',
    '#pragma once', 'namespace fm02 {',
    part(m, 'constexpr int kNumModulationSources', '// Numeric mirrors of Classic src/patch.h CvOperator'),
    part(e, 'enum EnvelopeStage', '  // Faithful output as float'),
    part(e, '  uint8_t stage() const', '  void TriggerHd'),
    part(e, '  static uint16_t MixU16', '  static float MixF'),
    part(e, '  EnvelopeTables tables_', '  // HD float state.'), '};',
    part(l, 'enum LfoWave', '  uint8_t RenderNaiveByte').replace('    phase_f_ = 0.0f;', '').replace('    intensity_f_ = 0.0f;', ''),
    part(l, '  uint8_t RenderNaiveByte', '    return static_cast<uint8_t>(scaled + 128);'),
    '    return static_cast<uint8_t>(scaled + 128);', '  }',
    part(l, '  bool triggered() const', '  static constexpr float kCycleEnd'),
    part(l, '  LfoTables tables_', '  // HD float state.'),
    '  Random* random_ = nullptr;', '};',
    'struct Matrix {',
    '  uint8_t modulation_sources_[32]{}, modulation_destinations_[27]{};',
    '  int16_t dst_[27]{};',
    '  uint8_t disable_envelope_auto_retriggering_[2]{};',
    part(v, '  static uint16_t U8U8Mul(', '  static uint8_t S16ShiftRight8'),
    part(v, '  static uint16_t U8MixU16(', '  static uint8_t HalfMix'),
    part(v, '  static uint8_t U8Mix(uint8_t a, uint8_t b, uint8_t balance)', '  static uint8_t U8Mix(uint8_t a, uint8_t b, uint8_t gain_a'),
    # 0..16383 plus or minus at most 63*255 is representable before saturation.
    '  static int16_t S16ClipU14(int x){return x<0?0:x>16383?16383:x;}',
    rows, '  }', '};', '} // namespace fm02',
]
Path(sys.argv[1]).write_text('\n'.join(data)+'\n')
