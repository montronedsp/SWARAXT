# SWARA XT for FM-1

Experimental firmware source for the M-VAVE FM-1 based on SWARA XT 1.4.2.
The current firmware checkpoint implements the dual oscillator engine, Classic
IR3109 filter, envelope and LFO modulation, matrix, preset library, arpeggiator
and sequencer, plus 16 original SWARA XT effects. Press FX and use K1 to select
an effect, K2 and K3 to adjust its controls, and K4 to enable or bypass it. FX1
and FX2 can be assigned in the modulation matrix. User sounds store the FX
settings. F08 reads earlier banks, and new saves require F08 or later.
Factory browse order begins with the original Shruthi programs,
then Extra, MontroneDSP, INIT, FM-1 and user slots. PLAY starts melodic sequence
playback by default. Step mode remains available for keyboard modulation.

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
  Run the script with the `fx` argument for F08.
  `platform/tools/build.py --fx --board fm1` is the target build
  frontend for a staged platform tree with the generated source inputs.

The firmware is a development candidate. Local qualification is separate from
hardware testing and release publication.

See [source provenance](docs/LICENSE_PROVENANCE.md), [platform licensing](platform/LICENSING.md)
and [platform license](platform/LICENSE).
