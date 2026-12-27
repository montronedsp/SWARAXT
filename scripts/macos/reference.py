# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check deterministic public capture inventory and the immutable PCM evidence."""
import json
from pathlib import Path
import struct

from policy import digest, require


def read_matrix(path):
    data = Path(path).read_bytes()
    require(data[:4] == b'SWC1', 'Wrong public Classic matrix format')
    rows = {}
    offset = 4
    while offset < len(data):
        width, = struct.unpack_from('<I', data, offset)
        offset += 4
        require(0 < width < 128, 'Invalid Classic scenario name')
        name = data[offset:offset + width].decode('ascii')
        offset += width
        rate, block, samples = struct.unpack_from('<diI', data, offset)
        offset += 16
        end = offset + 4 * samples
        require(end <= len(data) and samples > 0 and block > 0 and name not in rows,
                'Invalid or duplicate Classic matrix row')
        rows[name] = (rate, block, samples)
        offset = end
    required = {f'factory-{n}' for n in range(45)} | {
        f'rate-block-{rate}-{block}' for rate in (44100, 48000, 96000) for block in (64, 128, 512)
    } | {'sequencer-step', 'state-restore', 'quality-live', 'quality-reprepare'}
    required |= {f'{engine}-{quality}-{fx}' for engine in ('hd', 'original')
                 for quality in ('high', 'normal', 'eco') for fx in ('dry', 'fx')}
    require(len(rows) == 109 and required <= rows.keys() and {name for name in rows if name.startswith('factory-')}
            == {f'factory-{n}' for n in range(45)}, 'Incomplete Classic reference capture')
    return rows


def verify_contract(path):
    result = json.loads(Path(path).read_text())
    parameters = [item['id'] for item in result['parameters']]
    names = [item['name'] for item in result['factoryPrograms']]
    require(len(parameters) > 90 and len(parameters) == len(set(parameters))
            and 'filter_cutoff' in parameters, 'Incomplete public parameter inventory')
    require(len(names) == len(set(names)) == 45 and all(names)
            and all(row['state'] for row in result['factoryPrograms']), 'Incomplete factory/state capture')
    return {'parameters': len(parameters), 'factory_programs': len(names), 'sha256': digest(path)}


def verify_capture(first, second, contract):
    rows = read_matrix(first)
    require(rows == read_matrix(second) and digest(first) == digest(second), 'Public PCM capture is not repeatable')
    return {'scenarios': len(rows), 'sha256': digest(first), 'contract': verify_contract(contract)}
