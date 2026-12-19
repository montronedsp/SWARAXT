# SPDX-License-Identifier: GPL-3.0-only
"""Narrow, offline import from the audited Dinghy checkout. No Git transport."""
from pathlib import Path
import os,subprocess
src=Path(os.environ['FM_ROOT'])/'refs/dinghy'
pin='db6625d25f5f94ae244c4f013251126c68649007'
assert subprocess.check_output(['git','-C',src,'rev-parse','HEAD'],text=True).strip()==pin
dst=Path('platform')
dst.mkdir(exist_ok=False)
with subprocess.Popen(['git','-C',src,'archive',pin,'firmware','tools/build.py','tools/fm1pkg_make.py',
                       'tools/lz4blk.py','LICENSE','LICENSING.md','assets/fonts','tests/host.c','build.sh'],
                      stdout=subprocess.PIPE) as archive:
    subprocess.run(['tar','-x','-C',dst],stdin=archive.stdout,check=True)
    assert archive.wait()==0
p=dst/'firmware/src/dinghy.c'
s=p.read_text()
prefix='''/* SPDX-License-Identifier: GPL-3.0-only */
/* SWARA FM PLATFORM TEST. Modified 2026 by MontroneDSP.
 * Test oscillator and clock by zvenson, Dinghy v0.6.1. See LICENSING.md. */
#define APP_NAME "SWARA FM PLATFORM TEST"
#define STORE_MAGIC 0x314D4653u
#if BOARD_SMK37
#error This application is only for FM-1
#endif
'''
s=prefix+s[s.index('#include <stdint.h>'):s.index('#include "kit_link.h"')]
s=s.replace('#define LCD_MIRROR 1','// Mirror disabled.').replace('vel * 90u','vel * 44u').replace('127 -> 11430: four voices stay under full scale','127 -> 5588: leave room for click and 4 voices')
s=s.replace('static void play(uint32_t note, uint32_t vel);','''static void play(uint32_t note, uint32_t vel);
static uint8_t panel_note[128];
static void midi_release(uint32_t note);''')
s=s.replace('play(note, vel) : stop(note)','play(note, vel) : midi_release(note)').replace('#define MIDI_PANIC() all_off()','/* MIDI CC123 clears external ownership in kit_midi, local panic is explicit. */')
s+='''
static void midi_release(uint32_t note){if(note<128 && !panel_note[note])stop(note);}
#include "smoke.h"
'''
p.write_text(s)
p=dst/'tools/build.py'
s=p.read_text()
s=s.replace('PRODUCT = "FM-1_990"','PRODUCT = "FM-1_91401"').replace('VERSION = None','VERSION = "0.1"')
s=s[:s.index('    PRODUCT = BOARD_PREFIX[BOARD] + "0"')]+'''    if BOARD != "fm1" or a.release or os.environ.get("DINGHY_DEFS"):
        raise SystemExit("F01-C is locked to the FM-1 test build")
    name = "SWARA-FM-PLATFORM-TEST-F01-C.fwsc"
'''+s[s.index('    fm1pkg_make.SDK = a.sdk'):]
s=s.replace('print(f"warning: SDK','raise SystemExit(f"SDK')
p.write_text(s)
