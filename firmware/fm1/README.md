# SWARA XT for FM-1

In the local 91430 diagnostic, press ENV and turn SELECT to choose a fixed
1×, 2×, 4× or 8× step for both envelopes. Power-up selects 4×. On the FX
board K4 switches between Off and Fine. Active sounds saved on earlier
builds now use Fine. Their stored program, X/Y and power remain intact.

See the [performance and control guide](docs/F12-CONTROLS.md)
and [MIDI program map](docs/F12-MIDI.md). Hardware qualification is pending.
The notes below describe the earlier F10 baseline.

Experimental firmware source for the M-VAVE FM-1 based on SWARA XT 1.4.2.
F10 includes the dual oscillator engine, Classic IR3109 filter, modulation
matrix, preset library, arpeggiator and sequencer, plus sixteen board effects
and a stereo Clouds reverb at 44.1 kHz. On FX, K1 selects the board effect,
K2 and K3 adjust it, and K4 selects Off, Orig or Fine. Turn SELECT right for
Clouds. K1–K3 adjust Mix, Decay and Damping, and K4 switches reverb on or off.

SAVE prepares idle Classic audio for a verified write. Stop transport and
external clock, release notes and pedal, and follow the message on screen.
The board effect program and controls are stored in the sound. Clouds and
Fine are live controls. Older banks remain readable.

In Auto, the sequencer follows MIDI Start, clock and Stop over USB or TRS.
Continue restarts at the top. One input owns external transport at a time.
Clock alone supplies tempo. Int ignores external realtime commands.
Factory browse order begins with the original Shruthi programs,
then Extra, MontroneDSP, INIT, FM-1 and user slots. PLAY starts melodic sequence
playback by default. Step mode remains available for keyboard modulation.

## F12 local build

With the retained F10 ROM inventory, pinned Linux JieLi toolchain and AC79 SDK,
set the four environment variables FM_BUILD_MOUNT, FM_ROOT, JIELI_TOOLCHAIN
and AC79_SDK. FM_ROOT contains F10-review/Source/ROM. Run
`bash tools/build-f12.sh live` for 91430. It uses Stage scheduling and builds
a 56-sound XT bank in the build directory from the unchanged ROM. See the MIDI
map for the five renumbered Factory programs. The `bank` option builds 91429
with the earlier envelope response and FX modes. The `match` and `stage`
options reproduce 91427 and 91428 with the original 57 XT sounds. Each build
uses a fresh directory, Classic profiling and the correlated trace.
Installation requires separate owner approval.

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
