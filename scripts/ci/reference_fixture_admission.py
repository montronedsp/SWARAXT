# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Authenticate the reviewed 1.5.0 startup stimulus against fixed source pins."""

import hashlib


STIMULUS_HEADER = 'Tests/Support/ReferenceStimulus.h'
STIMULUS_SHA256 = '80953eb8190705c28cca8af67e488d74d579707af087f63b1ceacc2f572fd415'

# The layout appends one choice. The original 96 entries retain their exact source.
FX_LAYOUT = 'Source/Plugin/SwaraXtParameterLayout.cpp'
FX_LAYOUT_SHA256 = '9927df368d1806d415e95c1d61a82d094c6c9c0a3cc915a2dc24db3183ef42a3'
# 1.5.2 stabilizes the cutoff readback. The layout and its parser are
# authenticated separately, and the original audio cases still run unchanged.
CUTOFF_LAYOUT_SHA256 = '91e978541c0f0b6b338b4af8ae90f67fd60b88ed0663932f013a1db800fab5d5'
PARSER_SHA256 = 'c4ba26d5c6a6305b7095472603935c2959fd87f8f16962ff853272e5d2cf59c6'
FX_LAYOUT_BASELINE_SHA256 = (
    'ab614c6e86e37024cf6e35338baebecc1ccc049f23a0919236d214cf8168e13f',
    '153216cba505a7ca18605832820d156efa0862300a05076a24c5e55e8d158c44',
)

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
    if relative == FX_LAYOUT and expected in FX_LAYOUT_BASELINE_SHA256:
        normalized = data.replace(b'\r\n', b'\n')
        current_digest = hashlib.sha256(normalized).hexdigest()
        if current_digest == FX_LAYOUT_SHA256:
            return True
        if current_digest == CUTOFF_LAYOUT_SHA256:
            wrapper = read_bytes(root, 'Source/Tuning/RealFromChars.h').replace(b'\r\n', b'\n')
            if hashlib.sha256(wrapper).hexdigest() != PARSER_SHA256:
                raise RuntimeError('Reference checksum mismatch: Source/Tuning/RealFromChars.h')
            return True
        # The Apple parser wrapper forwards the identical standard-library
        # call on Windows/Linux. Admit only the reviewed wrapper and call site.
        if current_digest == '2847cc591b30f3cb9ecac2c28b530fa6d0e28d9007549c38a6d339be71527dd4':
            header = b'#include "Tuning/RealFromChars.h"\n'
            call = b'tuning::detail::realFromChars(first, last, number)'
            original = normalized.replace(header, b'', 1).replace(
                call, b'std::from_chars(first, last, number, std::chars_format::general)', 1)
            wrapper = read_bytes(root, 'Source/Tuning/RealFromChars.h').replace(b'\r\n', b'\n')
            if (normalized.count(header) == normalized.count(call) == 1
                    and hashlib.sha256(original).hexdigest() == FX_LAYOUT_SHA256
                    and hashlib.sha256(wrapper).hexdigest()
                    == PARSER_SHA256):
                return True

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
