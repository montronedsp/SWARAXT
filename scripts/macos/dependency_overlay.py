# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Materialize the verified JUCE ChannelType correction in the build tree."""
import argparse
import hashlib
from pathlib import Path

BEFORE = '445a53855d3fabc8304db1fdd465b43718924644864a9f429ca4839f00eb930a'
AFTER = '5f1308b04dbaf4646ac420001068b2b90f41c0977a61fce5931ac6988ffa7675'
HEADER = 'juce_audio_basics/buffers/juce_AudioChannelSet.h'


def apply(source, overlay):
    original = source.resolve() / HEADER
    output = overlay.resolve() / HEADER
    if original == output or output.is_relative_to(source.resolve()) or output.is_symlink():
        raise ValueError('ChannelType overlay must be in a separate build directory')
    data = original.read_bytes()
    if hashlib.sha256(data).hexdigest() != BEFORE:
        raise ValueError('Unexpected pinned JUCE 9.0.1 channel header')
    anchor = b'    enum ChannelType\r\n'
    if data.count(anchor) != 1:
        raise ValueError('Unexpected ChannelType declaration')
    patched = data.replace(anchor, b'    enum ChannelType : unsigned int\r\n')
    if hashlib.sha256(patched).hexdigest() != AFTER:
        raise ValueError('Unexpected ChannelType overlay digest')
    if not output.is_file() or output.read_bytes() != patched:
        output.write_bytes(patched)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('overlay', type=Path)
    args = parser.parse_args()
    apply(args.source, args.overlay)
