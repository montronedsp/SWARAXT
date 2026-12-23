# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Compare normal PI32v2 direct paths from a staged dinghy.map and dinghy.dis.

Run alongside clouds_stack.py. Includes the wrapped two-interrupt case and
multiline conditional branches. Register calls and exception frames are
outside this estimate. A physical watermark is still required.
"""
import bisect
import re
import sys
from pathlib import Path

root = Path(sys.argv[1])
symbols = (root / "dinghy.map").read_text()
dis = (root / "dinghy.dis").read_text()
ranges = {name: (int(addr, 16), int(size, 16)) for addr, size, name in
          re.findall(r"^([0-9a-f]+) .+ F \.text\s+([0-9a-f]+) (\S+)$", symbols, re.M)}
rows = [(int(m[1], 16), m.start()) for m in
        re.finditer(r"^ *([0-9a-f]+):[ \t]+[0-9a-f]{2} ", dis, re.M)
        if int(m[1], 16) >= 0x2000000]
assert rows and rows == sorted(rows)


def first(address):
    i = bisect.bisect_left(rows, (address, 0))
    return rows[i][1] if i < len(rows) else rows[-1][1] + 80


frames, edges, indirect = {}, {}, {}
for name, (addr, size) in ranges.items():
    text = dis[first(addr):first(addr + size)]
    if not text:
        continue
    callees = re.findall(r"\b(?:call|goto) -?\d+(?:\n\s*})? <([^ +]+) :", text)
    edges[name] = {x for x in callees if x in ranges and x != name}
    registers = re.findall(r"\bcall r\d+\b", text)
    if registers:
        indirect[name] = len(registers)
    saved = 0
    for group in re.findall(r"\[--sp\] = ([^#\n]+)", text):
        for reg in group.strip().strip("{}").split(","):
            span = re.fullmatch(r"r(\d+)-r(\d+)", reg.strip())
            saved += 4 * (1 + int(span[1]) - int(span[2])) if span else 4
    frames[name] = sum(map(int, re.findall(r"\bsp \+= -(\d+)", text))) + saved


def longest(name, via=None, path=()):
    if name in path or name not in frames:
        return -1, []
    if via == name:
        via = None
    best = (0, []) if via is None else (-1, [])
    for child in sorted(edges[name]):
        best = max(best, longest(child, via, path + (name,)))
    if best[0] < 0:
        return best
    return frames[name] + best[0], [name] + best[1]


def report(start, via=None):
    total, chain = longest(start, via)
    if total < 0:
        print(via, "no separate direct path")
    else:
        print(start, via or "overall", total, " -> ".join(chain))
    return total


print("Excluded register calls by caller", indirect)
for symbol in ("isr_timer5", "isr_alnk0"):
    assert "[--sp] = {psr, rets, reti}" in dis.partition("\n" + symbol + ":\n")[2][:100]
nested = 2 * 28
for irq in ("fm1_alnk0_irq", "fm1_timer5_irq"):
    assert irq in frames
    nested += report(irq)
    for sink in ("scan_pages", "rescan_group", "save_entry", "initialize_group", "commit_group",
                 "prefs_commit", "load_sound", "store_read", "cloud_service", "fl_erase4k", "fl_write"):
        assert longest(irq, sink)[0] == -1, (irq, sink)
print("Combined IRQ estimate with both wrappers", nested)
assert nested < 7936
assert 0 < report("fm1_cstart") < 24320
assert 0 < report("fm1_cstart", "cloud_service") < 24320
for key in ("prefs_commit", "prefs_erase", "commit_group", "save_entry", "read_entry", "initialize_group"):
    report("fm1_cstart", key)
