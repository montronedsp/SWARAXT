# Source provenance

SWARA XT firmware adaptations follow the repository and file-level GPL notices.
The FM-1 platform is derived from Dinghy, revision db6625d25f5f94ae244c4f013251126c68649007,
with the original notices in [platform/LICENSING.md](../platform/LICENSING.md).
The combined firmware is GPL-3.0-only. Shruthi code and ROM derivations retain
Emilie Gillet's and the original contributors' attribution. The screen mirror
has its own MIT notice and Terminus its OFL notice.

The independent reference inputs include the SWARA XT 1.4.2 source and pinned
Shruthi dependencies, Dinghy, Bowzee and M-Flasher. Build tooling identifies the
reference revisions and expected input hashes. Third-party SDK payloads, compiler
binaries, previous firmware images, personal backups and test output belong in
external build and reference directories. The project includes no vendor SDK or
private backups. The MontroneDSP and SWARA XT marks remain the owner's artwork.


## F08 effects

The streaming effects adapt Emilie Gillet's Shruthi DSP via SWARA XT's
BoardEffects and BoardArithmetic. The ROM generator verifies the pinned
BoardResources source before extracting the 13 used tables from Shruthi
revision 56bfe78a27cd7430ab4531439d4efc2834353b17. The post-DAC sections and
gain are derived from MontroneDSP's BoardPostDacFilter. The DSP retains its
GPL-3.0-or-later notices.
