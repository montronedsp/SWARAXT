# SWARA XT FM-1

MontroneDSP · Published preview 1.0.0-rc.2. Physical qualification is pending. [Pre-release downloads](https://github.com/montronedsp/SWARAXT/releases/tag/fm1-v1.0.0-rc.2).

SWARA XT FM-1 provides the SWARA XT 1.4.2 dual oscillator engine, Classic IR3109 filter, modulation matrix, arpeggiator, sequencer, sixteen board effects and independent Clouds-derived stereo reverb. The 56 XT factory sounds and three onboard sounds are followed by 128 user sounds and 64 user sequences.

Press ENV and turn SELECT to choose 1×, 2×, 4× or 8× envelope steps. On FX, K1 selects the program and K4 switches the board off or on. SEL switches ordinary delays between clean HD and Legacy. Turn SELECT right for Clouds.

New user sounds include board power, program, X/Y, delay quality and all Clouds controls. FX LOCK affects recall only. GLOBAL saves preferences automatically after playback and tails stop. Wait for G to disappear before power-off.

See the [performance and control guide](docs/F12-CONTROLS.md), [MIDI program map](docs/F12-MIDI.md) and [installation guide](docs/FLASHING.md).

## Local review

Blank storage is ready for SAVE. The firmware recognizes existing SWARA libraries and compatible older records at startup. GLOBAL → SYSTEM offers recovery only when incompatible data blocks a write. Before reclaiming that data, make and verify a full-flash backup. This change follows the original RC5 review builds identified in the qualification report.

On the RC5 branch, press SAVE, turn SELECT for the destination and use K2 on Sound to include the current sequence. SEL commits or asks before overwriting. HOME cancels a waiting request. For review evidence see the [architecture inventory](docs/STABILIZATION.md) and [qualification and hardware procedure](docs/RC5-QUALIFICATION.md).

## Local build

Use the pinned Linux JieLi toolchain and AC79 SDK with the retained F10 ROM inventory. Set FM_BUILD_MOUNT, FM_ROOT, JIELI_TOOLCHAIN and AC79_SDK. FM_ROOT contains F10-review/Source/ROM. Run `bash tools/build-f12.sh rc` for the standard candidate (FM-1_91439). Use `bash tools/build-f12.sh rc-trace` for the diagnostic candidate (FM-1_91440) with per-block scheduling telemetry. Both are local 1.0.0-rc.5 review builds. Historical checkpoints are pinned by their source revisions.

## Development

- Desktop reference: SWARA XT commit `3c9300fed91e7fbb50b305d61193d1eb8bb6f0e5`.
- Check out the pinned submodules. The source generators and tests are in
  `host/`, `tools/` and `tests/`.
- Use the Linux JieLi PI32v2 toolchain and the supported AC79 SDK. Set
  `JIELI_TOOLCHAIN`, `AC79_SDK`, `FM_BUILD_MOUNT`, `FM_ROOT` and `TMPDIR`
  for a dedicated writable build mount. Keep the checkout in
  `$FM_ROOT/SWARAXT` for the supplied historical qualification scripts.
- `tools/build-instrument.sh` uses externally supplied, pinned reference
  builds and earlier comparison artifacts. Those inputs and generated ROMs
  are not part of this source snapshot. It validates their hashes before use.
  Run the script with the `clouds` argument for F10.
  `platform/tools/build.py --clouds --board fm1` is the target build
  frontend for a staged platform tree with the generated source inputs.

The firmware is a development candidate. Local qualification is separate from
hardware testing and release publication.

See [source provenance](docs/LICENSE_PROVENANCE.md), [platform licensing](platform/LICENSING.md)
and [platform license](platform/LICENSE).
