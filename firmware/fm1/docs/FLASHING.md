# Installing SWARA XT on the FM-1

**Public pre-release 1.0.0-rc.2 by MontroneDSP. Physical qualification is pending.**

Use the [pre-release downloads](https://github.com/montronedsp/SWARAXT/releases/tag/fm1-v1.0.0-rc.2) and make a verified full-flash backup before installation.

## Check your hardware

Use the **Model** and **Flash Chip** fields in M-Flasher to identify your unit. Both chips below have 1 MiB of flash.

| FM-1 flash chip | What has been verified |
| --- | --- |
| **UC25HQ80 · JEDEC `0xB36014`** | Recognized by the source. Earlier SWARA XT test builds have run on an FM-1 with this chip. Physical testing of the current candidate, including MIDI timing and persistent preset writes, is still pending. |
| **Puya P25Q80 · JEDEC `0x856014`** | Recognized by the source. Physical SWARA XT qualification on this chip is still pending. |

Use this package only for the M-VAVE FM-1 with one of the two listed 1 MiB chips. The SMK-37, Fame MiniFM and other models are outside this release's scope. Installing alternative firmware can leave the unit unable to start or make existing presets unreadable. Keep a complete backup from your own FM-1 before making any change.

## Candidate identity

SWARA XT FM-1 by MontroneDSP, version 1.0.0-rc.2, is a release candidate awaiting physical qualification. The firmware-only package is named SWARA-XT-FM1-1.0.0-rc.2.fwsc. M-Flasher displays the transport-compatible FM-1_91435 identifier inside that package. Verify the SHA-256 supplied with the candidate before installation.

Installing firmware and initializing storage are separate actions. This candidate writes GLOBAL preferences automatically when idle. Before testing, verify the full backup and reserve empty user slots. Keep the backup for rollback because older firmware can miss newer sound pages and settings. Verify a complete full-flash backup before confirming initialization. See the [control guide](F12-CONTROLS.md) for the exact GLOBAL → SYSTEM procedure.

## Connect and back up

1. Download and install **M-Flasher** for your computer. The upstream guide includes screenshots of the device screen, flash map and recovery controls. [Download M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/) · [Illustrated guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) · [M-Flasher source](https://github.com/jvitkauskas/m-flasher)
2. Turn down MASTER, close MIDI applications and connect one FM-1 directly with a reliable USB data cable. Use a stable power source for the unit and computer.
3. Enter Download Mode. With working stock firmware, connect the powered-on FM-1 and click **Download Mode** in M-Flasher. If your unit already has **m-bootloader**, hold **REC** while powering on. On m-bootloader, **PLAY** at power-on opens its recovery menu. Follow the [upstream connection instructions](https://jvitkauskas.github.io/m-apps/flasher/guide/) for other installed firmware.
4. Wait for M-Flasher to show a connected FM-1 in Download Mode. Confirm the model, flash chip and bootloader it reports. If identification fails or the model or chip differs from the release notes, stop before selecting any write operation.
5. Choose **Backup Full Flash**, then **Save Full Backup**. This captures the existing firmware, presets, settings and device-specific data. Keep the backup image and its companion metadata together.
6. Confirm the image is **1,048,576 bytes** for an FM-1 with either listed chip. Compute its SHA-256 and compare it with the checksum in the backup metadata. Keep a second private copy and repeat the checksum on that copy. The files may contain device-specific information and user data.

On Windows, use `Get-FileHash -Algorithm SHA256 -LiteralPath 'your-backup.bin'` in PowerShell. On Linux, use `sha256sum 'your-backup.bin'`. On macOS, use `shasum -a 256 'your-backup.bin'`. Substitute the actual backup filename.

## Install the pre-release

1. Download the official SWARA XT **`.fwsc`** for the supported FM-1 revision and compare its SHA-256 with the published checksum.
2. In Download Mode, choose **Flash Firmware** and select that file. Open **Review & Flash**. Confirm that the package targets your FM-1 and review the tool's flash map. The verified application range is 0x04000–0x92FFF. The package uses transport identity FM-1_91435. Use the firmware-only operation with the existing bootloader preserved. Cancel if the plan targets the bootloader, calibration or user storage, or differs from the release instructions.
3. Confirm **Write … Sectors**. Keep the FM-1 connected and powered until M-Flasher reports that the operation and verification have completed. If the tool reports an error, follow the [upstream troubleshooting guide](https://jvitkauskas.github.io/m-apps/flasher/guide/).
4. Power-cycle the FM-1 after the tool confirms it is safe. Check that the SWARA XT startup screen appears. At low volume, play and release a note, load a read-only factory sound and confirm that the sound browser and sequencer respond. Check preset saving only after the factory sound and basic playback checks succeed. Use an empty user slot for the first save, then restart and recall it.

## Return to your original firmware

- **Restore your original firmware and data together.** Enter Download Mode, choose **Restore Full Flash**, and select the original verified backup from this exact unit. Review the model, chip and proposed sectors before confirming. The upstream guide documents the option to keep the current bootloader when restoring an older backup. Use that option when you want to retain the working bootloader. A full restore replaces the current data with the saved snapshot.
- **Reinstall only the stock application.** If you have an official M-VAVE `.fwsc` for the exact FM-1 model and supported chip, use **Flash Firmware** and review the firmware-only plan. A stock firmware package does not recover the presets or settings from your original backup.
- **If Download Mode is unavailable**, keep the verified backup and consult upstream recovery guidance. Use only a backup from your own unit.

[Maintained M-Flasher guide and recovery screenshots](https://jvitkauskas.github.io/m-apps/flasher/guide/)
