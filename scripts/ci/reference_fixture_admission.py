# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Authenticate the reviewed 1.5.0 startup stimulus against fixed source pins."""

import hashlib


STIMULUS_HEADER = 'Tests/Support/ReferenceStimulus.h'
STIMULUS_SHA256 = '78ea46d599c906c69a659b637053f617cb427cd7a7c3c8a6bc3d24e86f3b43cb'

# First digest is the fixture named by the existing sealed reference package.
# Second digest pins the reviewed fixture that establishes the same stimulus
# explicitly before rendering. Audio references and package digests are unchanged.
REVIEWED_FIXTURES = {
    'Tests/AudioRegression/AudioRegressionTestsMain.cpp': (
        'eb9c8b925cfdee8cba18a4f3e654a1201eff4e9e0eda6fa0e244da45b11893af',
        '8b4db8cf9a1ad11eefd848da4abf55f67d749eb836317b9b99a75cc76ba1ea06',
    ),
    'Tests/Filter/DualSvfIntegrationAuditMain.cpp': (
        '7df574582c950eaba8f5c84b2f658d86cad615a42c8a0c756f1b8ca0111aeac6',
        '511be7b26a5799b7b3b9dcbe424e0cc3e15114352576b3a13246befd46a69919',
    ),
    'Tests/Filter/DualSvfSection2TestsMain.cpp': (
        '28a786a37a34d217d740309cde643c99d43c124ced8aae68fd0133c8e2e36b93',
        'c4d0355f408f9336b2044c9ea6a74f861a73132e8e0757cbd2338464b72f6519',
    ),
    'Tests/Parity/DspFxIntegratedExactParityTestsMain.cpp': (
        '4a211890fe7bcaafebc2595b61863dcb5ea35b3430ca358ad77680ae8a48ea6b',
        '7830989af417d87221ee56d6e581684a283bc8fca0f213173108c4c22bc401a5',
    ),
}


def check_fixture_override(read_bytes, root, relative, expected, data):
    """Return whether this fixture uses a reviewed source pin."""
    pair = REVIEWED_FIXTURES.get(relative)
    if pair is None or expected != pair[0]:
        return False

    current_digest = hashlib.sha256(data.replace(b'\r\n', b'\n')).hexdigest()
    if current_digest != pair[1]:
        raise RuntimeError('Reference checksum mismatch: ' + relative)

    try:
        stimulus = read_bytes(root, STIMULUS_HEADER)
    except (RuntimeError, OSError) as error:
        raise RuntimeError('Reference checksum mismatch: ' + STIMULUS_HEADER) from error
    if hashlib.sha256(stimulus.replace(b'\r\n', b'\n')).hexdigest() != STIMULUS_SHA256:
        raise RuntimeError('Reference checksum mismatch: ' + STIMULUS_HEADER)
    return True
