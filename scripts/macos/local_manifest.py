# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Seal a local Universal build and create a source-bound QA manifest."""
import argparse
import json
from pathlib import Path
import subprocess

from ci import FORMAT_PATHS, bundle_inventory
from policy import ARCHES, admit


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--source-sha', required=True)
    cli.add_argument('--bundles', type=Path, required=True)
    cli.add_argument('--output', type=Path, required=True)
    args = cli.parse_args()
    source = admit(args.source_sha)
    with args.output.open('x') as stream:
        for path in FORMAT_PATHS.values():
            subprocess.run(['codesign', '--force', '--sign', '-', '--timestamp=none', args.bundles / path],
                           check=True, timeout=60)
        bundles, files = bundle_inventory(args.bundles, source['version'], ARCHES)
        json.dump({'source': source, 'stage': 'universal', 'decision': 'PASS',
                   'scope': 'local Universal bundle validation', 'bundles': bundles, 'files': files}, stream, indent=2)
        stream.write('\n')
