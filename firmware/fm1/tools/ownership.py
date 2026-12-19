# SPDX-License-Identifier: GPL-3.0-only
"""Apply F01-C ownership and boot-mute adaptations to a fresh platform import."""
from pathlib import Path
src=Path('platform/firmware/src')
p=src/'kit_midi.h'
s=p.read_text()
a=s.index('static void key_note(')
s=s[:a]+'#include "ownership.h"\n\n'+s[a:]
s=s.replace('{ mk_note(1, d1, d2);','{ incoming_note(channel_bit((uint32_t)src,st),d1,d2);')
s=s.replace('0x90u) mk_note(0, d1, 0);','0x90u) incoming_note(channel_bit((uint32_t)src,st),d1,0);')
a=s.index('                uint32_t k;',s.index('if (d1 == 120u'))
b=s.index('            }',a)
s=s[:a]+'                clear_owner(channel_bit((uint32_t)src,st));\n'+s[b:]
p.write_text(s)
p=src/'dinghy.c'
p.write_text(p.read_text().replace('!panel_note[note])stop','!panel_note[note] && !incoming[note])stop'))
p=src/'platform.c'
p.write_text(p.read_text().replace('master_q12 = 2048;', 'master_q12 = 0; /* Silent until the first valid ADC result. */'))
