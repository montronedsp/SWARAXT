#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Build Dinghy (on Felucca / SLOOP's platform): the app, the update loader and an installable .fwsc package.

  tools/build.py [--release X.Y[-suffix]] [--board fm1|smk37] [--model pro|elite|mke]

Outputs in build/: dinghy.bin (app), loader/ota.bin (update loader),
dinghy.fwsc (package). See README.md for the toolchain and the SDK.

--board smk37 (or BOARD=smk37) builds for the M-Vave SMK-37 (docs/SMK37.md): -DBOARD_SMK37=1 for the app and the
loader, identity SMK-37 Pro_990 (release X.Y: SMK-37 Pro_99Y), the SMK flash layout (fm1pkg_make.py, app slot
0x97400), the package build/dinghy-smk37.fwsc. --model elite / mke (or MODEL=) with smk37: the same build under the
SMK-37 Elite's or the MKE-P37's model name (identity, loader and update record; -DSMK_MODEL), so M-Vave's updater
still takes that unit's factory package: dinghy-smk37-elite.fwsc, -mke.fwsc. The default stays the FM-1.

The JieLi toolchain is Linux x86-64 only. JIELI_TOOLCHAIN points at it; on
macOS (or with JIELI_DOCKER=1) each tool runs in a linux/amd64 container.
"""
import argparse
import hashlib
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
FW = SRC / "firmware"
OUT = SRC / "build"
GEN = OUT / "gen"
LDR = OUT / "loader"
sys.path.insert(0, str(SRC / "tools"))
import fm1pkg_make  # noqa: E402
import lz4blk  # noqa: E402

APP_XIP = 0x02000120                # app.bin offset 0 in the XIP map; the SPL jumps here
APP_SLOT = fm1pkg_make.APP_SLOT
LOADER_LOAD = 0x01C0A800
LOADER_NAME = b"usb_hid_ota.bin"    # the file name the SPL looks for
DOCKER_IMAGE = os.environ.get("JIELI_DOCKER_IMAGE", "debian:bookworm-slim")
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function"]   # keep -Os: with -O2 (unity
                                    # build, usb.c inside) the FM-1's USB-MIDI IN babbled on the device (OberVave, 2026-10-13)
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$")

# SDK files of AC79NN_SDK_V1.2.1_2023-12-13 (the tested version)
SDK_SHA256 = {
    "uboot.boot": "4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4",
    "cfg_tool.bin": "276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b",
    "cfg/eq_cfg_hw.bin": "41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d",
}

BOARD = "fm1"                       # fm1 (default) or smk37: BOARD env or --board
BOARD_PREFIX = {"fm1": "FM-1_99", "smk37": "SMK-37 Pro_99"}   # identity: prefix + minor (0: a dev build)
BOARD_DEFS = {"fm1": [], "smk37": ["-DBOARD_SMK37=1"]}
MODELS = {"pro": "SMK-37 Pro", "elite": "SMK-37 Elite", "mke": "MKE-P37"}   # smk37: one keyboard, three names
DATA_FAMILY = "DINGHY"              # the SMK store's owner tag (store.h): 1..7 of A-Z 0-9. Your fork: your own
SCREEN_NAME = "DINGHY"              # the update loader's screen (FM-1, ldr_screen.c): the name and its colour (RGB565)
SCREEN_COLOUR = 0xB47F              # lilac, #B48CFF
PRODUCT = "FM-1_91401"                # Dinghy: 99N (OUR_LOADER in the installer wants FM-1_9NN). Your fork: pick your own
VERSION = "0.1"                      # APP_VER for release builds


def toolchain():
    tc = os.environ.get("JIELI_TOOLCHAIN")
    if not tc or not (Path(tc) / "pi32v2" / "bin" / "clang").exists():
        raise SystemExit("JIELI_TOOLCHAIN must point at the JieLi Linux toolchain "
                         "(the directory with pi32v2/ and common/; see tools/get_toolchain.sh)")
    return Path(tc).resolve()


def use_docker():
    native = platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64")
    return os.environ.get("JIELI_DOCKER", "0" if native else "1") == "1"


def tc(tool, *args):
    """run a toolchain binary (pi32v2/bin/..., common/bin/...) with cwd SRC; paths relative to SRC"""
    rel = [str(Path(a).resolve().relative_to(SRC)) if isinstance(a, Path) else a for a in args]
    if tool == "cc":                # the toolchain's cc wrapper needs python3; call clang directly
        tool, rel = "pi32v2/bin/clang", ["-target", "pi32v2", *rel]
    if use_docker():
        cmd = ["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{SRC}:/work",
               "-v", f"{toolchain()}:/opt/jieli:ro", "-w", "/work", DOCKER_IMAGE, f"/opt/jieli/{tool}", *rel]
    else:
        cmd = [str(toolchain() / tool), *rel]
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit(f"build: {tool} failed")
    if r.stderr.strip():
        sys.stderr.write(r.stderr)
    return r.stdout


def tc_all(*cmds):
    with ThreadPoolExecutor(len(cmds)) as ex:
        return list(ex.map(lambda c: tc(*c), cmds))


# ---- update loader

def crc16(d, c=0):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else c << 1
        c &= 0xFFFF
    return c


def ldr_head(dcrc, a, b, attr, name):
    body = struct.pack("<HIIBBH16s", dcrc, a, b, attr, 0, 0, name)
    return struct.pack("<H", crc16(body)) + body


def ldr_wrap(image):
    """ota.bin = outer JLFS head (32 B) + inner head (32 B, load address) +
    blocks [clen u32][dlen u32][LZ4 block], dlen 4096 except the last"""
    blocks = bytearray()
    for i in range(0, len(image), 4096):
        raw = image[i:i + 4096]
        c = lz4blk.compress(raw)
        if len(c) > 4096 or lz4blk.decompress(c) != raw:
            raise SystemExit(f"loader: block {i // 4096} does not compress below 4096 B")
        blocks += struct.pack("<II", len(c), len(raw)) + c
    inner = ldr_head(crc16(image), len(image), LOADER_LOAD, 0, LOADER_NAME)
    body = inner + bytes(blocks)
    return ldr_head(crc16(body), 0x20, len(body), 0x41, LOADER_NAME) + body


def build_loader():
    LDR.mkdir(parents=True, exist_ok=True)
    src = FW / "loader"
    flags = [*CFLAGS, *BOARD_DEFS[BOARD], "-Ifirmware/hal", "-Ifirmware/src", f'-DLDR_NAME="{SCREEN_NAME}"',
             f"-DLDR_COLOUR={SCREEN_COLOUR:#x}u"]
    tc_all(("cc", "-c", src / "crt0_ldr.S", "-o", LDR / "crt0_ldr.o"),
           ("cc", *flags, "-c", src / "loader.c", "-o", LDR / "loader.o"))
    elf = LDR / "loader.elf"
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", src / "loader.ld",
       LDR / "crt0_ldr.o", LDR / "loader.o", "-o", elf)
    _, dis, hdr, syms = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, LDR / "loader.bin"),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-h", elf),
                               ("common/bin/objdump", "-t", elf))
    (LDR / "loader.dis").write_text(dis)
    for ln in hdr.splitlines():     # the loader rewrites the flash: nothing may run from XIP
        p = ln.split()
        if len(p) > 4 and p[1].startswith(".") and int(p[3], 16) >= 0x02000000 and int(p[2], 16):
            raise SystemExit(f"loader: section {p[1]} at {p[3]} is outside RAM")
    image = (LDR / "loader.bin").read_bytes()
    if not image or len(image) > 0x14000:
        raise SystemExit("loader: image empty or too big")
    ota = ldr_wrap(image)
    (LDR / "ota.bin").write_bytes(ota)
    bss = [int(ln.split()[0], 16) for ln in syms.splitlines() if ln.rstrip().endswith("_bss_end")]
    print(f"loader: image {len(image)} B at {LOADER_LOAD:#x}" + (f", bss end {bss[0]:#x}" if bss else ""))
    print(f"loader: ota.bin {len(ota)} B")
    return ota


# ---- app

def build_f12_bank():
    """Compact the FM-1 bank without editing the frozen XT reference."""
    source = (FW / "src/factory_bank.h").read_bytes()
    if hashlib.sha256(source).hexdigest() != "ae51087022d0a01157e35b346a4c5963707b0dc3ff086415349f5df6895e3278":
        raise SystemExit("Unexpected F12 factory reference")
    lines = source.splitlines(keepends=True)
    records = [i for i, line in enumerate(lines) if line.startswith(b'{"')]
    if len(records) != 57 or not lines[records[53]].startswith(b'{"Pong Fun",'):
        raise SystemExit("Unexpected F12 factory order")
    del lines[records[53]]
    GEN.mkdir(parents=True, exist_ok=True)
    (GEN / "f12_bank.h").write_bytes(b"".join(lines).replace(b"FACTORY_COUNT=57", b"FACTORY_COUNT=56"))


def build_app(voice, dual, classic, motion, song, factory, instrument, fx, clouds, schedule):
    flags = [*CFLAGS, *BOARD_DEFS[BOARD], "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", f'-DFELUCCA_ID="{PRODUCT}"',
             f'-DAPP_VER="{VERSION or "0.0"}"']
    if BOARD == "smk37":
        if not re.fullmatch(r"[A-Z0-9]{1,7}", DATA_FAMILY):
            raise SystemExit("DATA_FAMILY: 1..7 of A-Z 0-9")
        flags.append(f'-DDATA_FAMILY="{DATA_FAMILY}"')
    flags += os.environ.get("DINGHY_DEFS", "").split()   # (a test build: DINGHY_DEFS=-DFELUCCA_UAC=0 ./build.sh)
    # Production is one explicit combination. Checkpoint experiments below
    # are retained only for source replay and cannot select RC scheduling.
    if schedule in ("rc", "rc-trace"):
        build_f12_bank()
        flags.append("-DSWARA_F11=1")
        if schedule == "rc-trace":
            flags.append("-DSWARA_SCHED_TRACE=1")
        flags.extend(["-DSWARA_SCHED_REDRAW=1", "-DSWARA_SCHED_SERVICE=1",
                      "-DSWARA_SCHED_EARLY=1", "-DSWARA_F12=1", "-DSWARA_F12_BANK=1",
                      "-Ibuild/gen", "-DSWARA_F12_LIVE=1", "-DSWARA_F12_DLY=1",
                      "-DSWARA_F12_MODES=1", "-DSWARA_F12_STARTUP=1", "-DSWARA_F12_RC=1"])
    elif schedule:
        flags.append("-DSWARA_F11=1")
        if schedule in ("early", "match", "stage", "bank", "live", "dly", "modes", "startup"):
            flags.append("-DSWARA_SCHED_TRACE=1")
            if schedule != "match":
                flags.extend(["-DSWARA_SCHED_REDRAW=1", "-DSWARA_SCHED_SERVICE=1", "-DSWARA_SCHED_EARLY=1"])
            if schedule != "early":
                flags.append("-DSWARA_F12=1")
            if schedule in ("bank", "live", "dly", "modes", "startup"):
                build_f12_bank()
                flags.extend(["-DSWARA_F12_BANK=1", "-Ibuild/gen"])
            if schedule in ("live", "dly", "modes", "startup"):
                flags.append("-DSWARA_F12_LIVE=1")
            if schedule in ("dly", "modes", "startup"):
                flags.append("-DSWARA_F12_DLY=1")
            if schedule in ("modes", "startup"):
                flags.append("-DSWARA_F12_MODES=1")
            if schedule == "startup":
                flags.append("-DSWARA_F12_STARTUP=1")
        elif schedule != "base":
            flags.append("-DSWARA_SCHED_" + schedule.upper() + "=1")
    if dual:
        flags.append("-DSWARA_F02=1")
    if clouds:
        flags.append("-DSWARA_F09=1")
    if fx:
        flags.append("-DSWARA_F08=1")
    if instrument:
        flags.append("-DSWARA_F07=1")
    if factory:
        flags.append("-DSWARA_F06=1")
    if song:
        flags.append("-DSWARA_F05=1")
    if motion:
        flags.append("-DSWARA_F04=1")
    if classic:
        flags.extend(["-DSWARA_F03=1", "-DSWARA_F03_COMPACT=1", "-DSWARA_F03_PREVIEW=1"])
    cmds = [("cc", "-c", FW / "crt0.S", "-o", OUT / "crt0.o"),
            ("cc", "-c", FW / "hal" / "fm1_vec.S", "-o", OUT / "fm1_vec.o"),
            ("cc", "-c", FW / "hal" / "fm1_isr.S", "-o", OUT / "fm1_isr.o"),
            ("cc", *flags, "-c", FW / "src" / ("swara.c" if voice else "dinghy.c"), "-o", OUT / "dinghy.o")]
    objects = [OUT / "dinghy.o"]
    if dual:
        objects.append(OUT / "dual.o")
        cmds.append(("cc", *flags, "-std=c++14", "-fno-exceptions", "-fno-rtti",
                     "-fno-threadsafe-statics", "-c", FW / "src" / "dual.cpp", "-o", objects[-1]))
    tc_all(*cmds)
    elf = OUT / "dinghy.elf"
    ld = FW / "app.ld"
    if APP_SLOT != 0x8DFBC:          # another board's app slot (SMK-37): the same script, its XIP length
        txt = ld.read_text()
        if txt.count("LENGTH = 0x8DFBC") != 1:
            raise SystemExit("app.ld: the XIP LENGTH line was not found")
        ld = OUT / "app.ld"
        ld.write_text(txt.replace("LENGTH = 0x8DFBC", f"LENGTH = {APP_SLOT:#X}".replace("0X", "0x")))
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", ld, OUT / "crt0.o", OUT / "fm1_vec.o",
       OUT / "fm1_isr.o", *objects, "-o", elf)
    for sect in ("text.bin", "data.bin", "ramtext.bin"):
        (OUT / sect).unlink(missing_ok=True)
    *_, syms, dis, rt = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, OUT / "text.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".data", elf, OUT / "data.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".ram_text", elf, OUT / "ramtext.bin"),
                               ("common/bin/objdump", "-t", elf),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-d", "-j", ".ram_text", elf))
    (OUT / "dinghy.dis").write_text(dis)

    def symv(name):
        return int(re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M).group(1), 16)
    img = bytearray((OUT / "text.bin").read_bytes())
    # .ram_text and .data follow .text at their load addresses; crt0 copies them by words
    for sect, lname in (("ramtext.bin", "_rt_load"), ("data.bin", "_data_load")):
        load = symv(lname)
        if load % 4:
            raise SystemExit(f"{lname} {load:#x} is not word aligned")
        blob = (OUT / sect).read_bytes() if (OUT / sect).exists() else b""
        if blob:
            if load - APP_XIP < len(img):
                raise SystemExit(f"{lname} overlaps the image")
            img += b"\xff" * (load - APP_XIP - len(img))
            img += blob
    img += b"\xff" * (-len(img) % 4)
    (OUT / "dinghy.bin").write_bytes(img)
    return bytes(img), syms, dis, rt


def check(img, syms, dis, rt):
    errors, notes = [], []
    m = re.search(r"^([0-9a-f]+) .*\s_start$", syms, re.M)
    if not m or int(m.group(1), 16) != APP_XIP:
        errors.append(f"_start is not at {APP_XIP:#x}")
    if img[:4] != bytes.fromhex("04818000"):
        errors.append(f"image starts with {img[:4].hex()}, not the entry stub")
    rt_calls = [ln for ln in rt.splitlines() if re.search(r"\bcall\b", ln)]
    if rt_calls:                    # RAM code runs with the flash off: no calls into XIP
        errors.append(f".ram_text contains calls: {rt_calls[:3]}")
    else:
        notes.append(f".ram_text: {len([ln for ln in rt.splitlines() if LINE.match(ln)])} insns, no calls")
    for ln in dis.splitlines():     # nothing may call or load an address in the chip ROM
        mm = LINE.match(ln)
        if not mm:
            continue
        for v in re.findall(r"= (-?\d+) <|call -?\d+ <[^:>]*: ([0-9a-f]+) >", mm.group(3)):
            val = (int(v[0]) & 0xFFFFFFFF) if v[0] else int(v[1], 16) & 0xFFFFFFFF
            if 0xFFC00000 <= val < 0xFFD00000:
                errors.append(f"reference to ROM address {val:#010x}")
    if len(img) > APP_SLOT:
        errors.append(f"image {len(img)} B exceeds the app slot")

    def sym(name):
        mm = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
        return int(mm.group(1), 16) if mm else 0
    ram = sym("_bss_end") - 0x01C08000
    pool = sym("_pool_end") - 0x01C20000
    notes.append(f"image {len(img)} B of {APP_SLOT}; RAM .data+.bss {ram} B of 98304; pool {pool} B of 344064")
    if ram > 96 * 1024:
        errors.append(f"RAM .data+.bss {ram} B > 96 KiB")
    return errors, notes


# Every hardware register access lives in hal/. In src/ and loader/ (comments stripped):
#  - no volatile pointer cast, except of a C object's address (`*(volatile T *)&x`: a read-once
#    of a RAM flag shared with an ISR, e.g. usb.c ota_wire_send);
#  - no literal in a register or reserved window (core SFRs 0x10000-0x13FFF, SFC 0x40000-0x43FFF,
#    GPIO/IOMAP 0x50000-0x51FFF, CPU 0x1EE0000-0x1EEFFFF, RAM top 0x01C7F000- (boot info,
#    mailbox, vectors), XIP 0x02000000-0x020FFFFF);
#  - no inline asm, except the empty compiler barrier RING_PUBLISH() (emits no instruction);
#  - no HAL register macro (a hal/ #define that is, or expands to, a volatile access).
# Linker symbols (_bss_start[], _rt_load[], ...) are plain C objects and pass.
MMIO_LIT = re.compile(r"\b0x0*(1[0-3][0-9a-f]{3}|4[0-3][0-9a-f]{3}|5[01][0-9a-f]{3}|1ee[0-9a-f]{4}|"
                      r"1c7f[0-9a-f]{3}|20[0-9a-f]{5})u?l?\b", re.I)
MMIO_CAST = re.compile(r"\(\s*(?:const\s+)?volatile\b[^()]*\*\s*\)(?!\s*&)")
MMIO_ASM = re.compile(r"\b(?:__asm__|asm)\b(?!\s+volatile\s*\(\s*\"\"\s*:::\s*\"memory\"\s*\))")


def mmio_check():
    def strip(s):
        s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
        return re.sub(r"//[^\n]*", "", s)
    defs = {}
    for h in sorted((FW / "hal").glob("*.h")):
        for m in re.finditer(r"^#define\s+(\w+)(?:\([^)]*\))?\s+(.*)$", strip(h.read_text()), re.M):
            defs[m.group(1)] = m.group(2)
    regs = {n for n, b in defs.items() if re.search(r"\bvolatile\b", b)}
    while True:                                   # macros built on register macros (FM1_WR_LIMIT_H -> FM1_X2)
        more = {n for n, b in defs.items() if n not in regs and set(re.findall(r"\w+", b)) & regs}
        if not more:
            break
        regs |= more
    errors = []
    for f in sorted([*(FW / "src").glob("*.[ch]"), *(FW / "loader").glob("*.c")]):
        for no, ln in enumerate(strip(f.read_text()).splitlines(), 1):
            where = f"{f.relative_to(FW)}:{no}"
            for rx, what in ((MMIO_LIT, "register/window address"), (MMIO_CAST, "volatile pointer cast"),
                             (MMIO_ASM, "inline asm")):
                m = rx.search(ln)
                if m:
                    errors.append(f"{where}: {what} outside hal/ ({m.group(0).strip()}); add a hal/ helper")
            used = set(re.findall(r"\b[A-Z_][A-Z0-9_]*\b", ln)) & regs
            if used:
                errors.append(f"{where}: HAL register macro {sorted(used)[0]} outside hal/; use a hal/ helper")
    return errors


def main():
    global PRODUCT, VERSION, BOARD, APP_SLOT
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", metavar="X.Y", help="release build: identity FM-1_99Y, version string X.Y")
    ap.add_argument("--board", choices=sorted(BOARD_PREFIX), default=None,
                    help="target board: fm1 (default) or smk37 (default: $BOARD, else fm1)")
    ap.add_argument("--model", choices=sorted(MODELS), default=None,
                    help="smk37: the model name, pro (default), elite or mke (default: $MODEL, else pro)")
    ap.add_argument("--sdk", type=Path, help="JieLi AC79 SDK checkout (default: $AC79_SDK)")
    ap.add_argument("--schedule", choices=("base", "trace", "redraw", "service", "retry", "early", "match", "stage", "bank", "live", "dly", "modes", "startup", "rc", "rc-trace"),
                    help="FM-1 profiles, requires --clouds (rc-trace adds correlated timing diagnostics)")
    modes = ap.add_mutually_exclusive_group()
    modes.add_argument("--clouds", action="store_true", help="F09 Clouds reverb, FM-1 only")
    modes.add_argument("--fx", action="store_true", help="F08 SWARA XT effects, FM-1 only")
    modes.add_argument("--instrument", action="store_true", help="F07 SWARA XT, FM-1 only")
    modes.add_argument("--factory", action="store_true", help="F06 SWARA XT bank, FM-1 only")
    modes.add_argument("--song", action="store_true", help="F05 patterns, FM-1 only")
    modes.add_argument("--mod", action="store_true", help="F04 motion, FM-1 only")
    modes.add_argument("--classic", action="store_true", help="F03-D Classic trial, FM-1 only")
    modes.add_argument("--dual", action="store_true", help="F02 dual generator, FM-1 only")
    modes.add_argument("--voice", action="store_true", help="F01-D only, FM-1")
    a = ap.parse_args()
    if a.schedule and not a.clouds:
        ap.error("--schedule requires --clouds")
    BOARD = (a.board or os.environ.get("BOARD") or "fm1").lower().replace("-", "")
    if BOARD not in BOARD_PREFIX:
        raise SystemExit(f"BOARD={BOARD}: use fm1 or smk37")
    model = (a.model or os.environ.get("MODEL") or "pro").lower()
    if model not in MODELS or (model != "pro" and BOARD != "smk37"):
        raise SystemExit(f"MODEL={model}: pro, elite or mke, with BOARD=smk37")
    fm1pkg_make.set_board(BOARD)
    APP_SLOT = fm1pkg_make.APP_SLOT
    suffix = "" if BOARD == "fm1" else "-" + BOARD
    if model != "pro":              # another model name: identity, loader and update record (fm1_cc.h SMK_MODEL)
        BOARD_DEFS[BOARD] = [*BOARD_DEFS[BOARD], f'-DSMK_MODEL="{MODELS[model]}"']
        BOARD_PREFIX[BOARD] = BOARD_PREFIX[BOARD].replace(MODELS["pro"], MODELS[model])
        suffix += "-" + model
    if BOARD != "fm1" or a.release or os.environ.get("DINGHY_DEFS"):
        raise SystemExit("SWARA is locked to the FM-1 test build")
    name = "SWARA-FM-PLATFORM-TEST-F01-C.fwsc"
    if a.voice:
        PRODUCT, VERSION = "FM-1_91402", "0.2"
        name = "SWARA-FM-SAW-F01-D.fwsc"
    if a.dual:
        PRODUCT, VERSION = "FM-1_91403", "0.3"
        name = "SWARA-FM-DUAL-F02.fwsc"
    if a.classic:
        PRODUCT, VERSION = "FM-1_91407", "0.7"
        name = "SWARA-FM-CLASSIC-F03-D.fwsc"
    if a.mod:
        PRODUCT, VERSION = "FM-1_91408", "0.8"
        name = "SWARA-FM-MOD-F04.fwsc"
        a.classic = True
    if a.song:
        PRODUCT, VERSION = "FM-1_91409", "0.9"
        name = "SWARA-FM-PATTERN-F05.fwsc"
        a.mod = a.classic = True
    if a.factory:
        PRODUCT, VERSION = "FM-1_91410", "0.10"
        name = "SWARA-FM-FACTORY-F06.fwsc"
        a.song = a.mod = a.classic = True
    if a.clouds:
        a.fx = True
    if a.fx:
        a.instrument = True
    if a.instrument:
        PRODUCT, VERSION = "FM-1_91412", "0.12"
        name = "SWARA-FM-INSTRUMENT-F07-R1.fwsc"
        a.factory = a.song = a.mod = a.classic = True
    if a.fx:
        PRODUCT, VERSION = "FM-1_91413", "0.13"
        name = "SWARA-FM-FX-F08.fwsc"
    if a.clouds:
        PRODUCT, VERSION = "FM-1_91419", "0.19"
        name = "SWARA-FM-MIDI-F10.fwsc"
    if a.schedule:
        number = {"base": 21, "trace": 22, "redraw": 23, "service": 24, "retry": 25, "early": 26, "match": 27, "stage": 28, "bank": 29, "live": 30, "dly": 31, "modes": 32, "startup": 33, "rc": 39, "rc-trace": 40}[a.schedule]
        PRODUCT, VERSION = f"FM-1_914{number}", f"0.{number}"
        name = f"SWARA-FM-F{12 if number >= 26 else 11}-{a.schedule}.fwsc"
        if a.schedule in ("rc", "rc-trace"):
            VERSION = "1.0.0-rc.5"
            suffix = "-diagnostics" if a.schedule == "rc-trace" else ""
            name = f"SWARA-XT-FM1-{VERSION}{suffix}.fwsc"
    fm1pkg_make.SDK = a.sdk
    for rel, sha in SDK_SHA256.items():          # fail early without the SDK
        if hashlib.sha256(fm1pkg_make.sdk_file(rel)).hexdigest() != sha:
            raise SystemExit(f"SDK {rel} differs from AC79NN_SDK_V1.2.1; the package will not match the reference")
    OUT.mkdir(parents=True, exist_ok=True)
    ota = build_loader()
    img, syms, dis, rt = build_app(a.voice or a.dual or a.classic, a.dual or a.classic, a.classic, a.mod, a.song, a.factory, a.instrument, a.fx, a.clouds, a.schedule)
    errors, notes = check(img, syms, dis, rt)
    hal_err = mmio_check()
    errors += hal_err
    if not hal_err:
        notes.append("register access: hal/ only (src/, loader/ clean)")
    for n in notes:
        print("  ok   ", n)
    for e in errors:
        print("  FAIL ", e)
    if errors:
        raise SystemExit("build: checks failed")
    pkg = fm1pkg_make.ufw(fm1pkg_make.flash_image(img, fm1pkg_make.KEY), ota, PRODUCT)
    (OUT / name).write_bytes(pkg)
    print(f"app      {OUT / 'dinghy.bin'}  {len(img)} B")
    print(f"loader   {LDR / 'ota.bin'}  {len(ota)} B")
    print(f"package  {OUT / name}  {len(pkg)} B, identity {PRODUCT}" + (f", board {BOARD}" if BOARD != "fm1" else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
