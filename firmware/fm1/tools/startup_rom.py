#!/usr/bin/env python3
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only
"""Retain PCM exactly, emit a minimal PCM WAV and a lossless startup ROM."""
import argparse
import hashlib
from pathlib import Path
import struct
import wave

def encode(samples):
    result = bytearray()
    last, slope = 0, 0
    for sample in samples:
        error = sample - last - slope
        if -127 <= error <= 127:
            result.append(error & 255)
        else:
            result.append(128)
            result += struct.pack("<h", sample)
        slope = sample - last
        last = sample
    return bytes(result)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("clean", type=Path)
    parser.add_argument("header", type=Path)
    args = parser.parse_args()
    with wave.open(str(args.input), "rb") as source:
        assert (source.getnchannels(), source.getsampwidth(), source.getframerate(), source.getnframes()) == (1, 2, 44100, 83790)
        pcm = source.readframes(source.getnframes())
    samples = struct.unpack("<83790h", pcm)
    assert samples[0] == samples[-1] == 0
    compressed = encode(samples)
    with wave.open(str(args.clean), "wb") as target:
        target.setparams((1, 2, 44100, len(samples), "NONE", "not compressed"))
        target.writeframes(pcm)
    sha = hashlib.sha256(pcm).hexdigest()
    lines = ["/* Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-only",
             " * Original startup sound. Lossless second-difference byte stream.",
             f" * PCM SHA-256 {sha} */", "#pragma once", "#include <stdint.h>",
             f"enum {{ STARTUP_FRAMES = {len(samples)} }};",
             "static const uint8_t startup_rom[] = {"]
    for i in range(0, len(compressed), 24):
        lines.append("    " + ",".join(str(x) for x in compressed[i:i+24]) + ",")
    lines += ["};", ""]
    args.header.write_text("\n".join(lines))
    print("PCM SHA-256", sha, "frames", len(samples), "encoded bytes", len(compressed))
if __name__ == "__main__":
    main()
