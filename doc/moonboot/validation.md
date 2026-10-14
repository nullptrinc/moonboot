# Validation provenance

The imported courbet board handoff, fastboot console change, DSC/frame refresh
path, picker command and drawing code match the source used for the currently
installed, owner-tested Project Lunar bootloader. Generated asset comments may
differ; their C data is identical.

The installed version has passed physical checks on the owner's Mi 11 Lite 4G:

- Clean picker text and highlighting, volume/power navigation.
- Lunar loading from the 4-GiB UFS root filesystem.
- PixelOS chainloading with the owner's existing apps and data retained.
- A centered boot splash and automatic Linux console handoff.
- Repeated normal reboots with stock DTBO, recovery and vbmeta retained.

Publication validation additionally checks:

- Fresh standalone compilation of diagnostic and permanent firmware.
- Host rendering of both selections and splash under ASan/UBSan.
- Lossless asset regeneration and preview equality with the installed UI.
- Packaging of the already-tested U-Boot binary and the original boot backup
  reproduces the installed 128-MiB dual-boot container byte for byte.
- The packaged Android tail remains byte-identical to the original trimmed
  payload, and malformed/overlapping packaging inputs are rejected.

These publication checks do not flash a phone. The newly rebuilt artifacts have
not replaced the installed firmware. Device-specific profiles, Android payloads,
partition backups and generated firmware binaries are deliberately not committed.
