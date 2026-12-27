<!-- SPDX-FileCopyrightText: 2026 MontroneDSP -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# SWARA XT macOS QA packaging

The Universal product is built for macOS 11 or later with JUCE 9.0.1. The
workflow qualifies the product on native Intel and Apple silicon runners.
Local build and hosted verification procedures are documented in
[MAC-FREE-01](../../docs/engineering/MAC-FREE-01.md).

Stage C uploads a `universal-bundles.tar.gz` and `report.json`. Unpack the
archive in an empty directory on a Mac. Check out the exact recorded revision,
with the pinned Shruthi and avrlib submodules. Supply a pristine JUCE
checkout at the pinned revision for the corresponding source archive.
The checkout version is read from CMake and compared with all three bundles.
The package builder requires Python 3.11 or newer.

```bash
python3 -B scripts/macos/package_release_candidate.py \
  --source-sha "$(git rev-parse HEAD)" --report /path/to/report.json \
  --bundles /path/to/extracted-universal --juce /path/to/JUCE \
  --output /path/to/new-qa-distribution
```

The same command accepts a locally generated manifest. Build the three Release
targets with macOS deployment 11.0 and both architectures, then create the
manifest. This seals the three supplied build bundles ad hoc.

```bash
python3 -B scripts/macos/local_manifest.py --source-sha "$(git rev-parse HEAD)" \
  --bundles build/mac-release/SwaraXT_artefacts/Release --output build/mac-qa-report.json
```

The package builder validates both architectures, plug-in identities, the
archive round trip, and the installer tree and permissions. The unsigned
QA installer has its own receipt and contains AU and VST3. The ZIP also
contains the Standalone application and license notices. The corresponding
source has the original pinned JUCE and the build-local overlay code.
The manifest and checksum list bind the three delivery archives to their inputs.

Distribution signing and notarization are separate local release operations.
The public workflow requires no signing credentials.
