# Courbet build and packaging

## Scope and base

This branch preserves the working SM7150 base at
`f8c04469e8284aa2f1691a30aa3b7dc59fa0b8cd` (2026.01-rc3), including its donor
fixes, then applies the Project Lunar changes as a cherry-picked commit series.
It is not a port to U-Boot 2026.10. The boot chain retains Xiaomi's XBL and ABL.

The firmware uses a private control DTB converted from the
[Lunar courbet kernel's](https://github.com/nullptrinc/linux-courbet/tree/courbet-bringup)
compiled `sm7150-xiaomi-courbet.dtb`. The stock Android DTB remains in the outer
Android boot image so ABL can apply its original overlays. MoonBoot preserves
that runtime Android DTB separately for Android chainloading.

## Build dependencies

Linux needs an AArch64 GNU cross compiler, GNU make, a host C/C++ compiler, bison,
flex, pkg-config, OpenSSL and GnuTLS development files, Python 3 and device tree
compiler tools (`dtc`, `fdtget`, `fdtput`). Python Pillow is needed only to
regenerate artwork. On Apple Silicon the builder supports the Homebrew
`aarch64-elf-` toolchain, GNU make, OpenSSL 3, GnuTLS and dtc.

Override `CROSS_COMPILE`, `HOSTCC`, `HOSTCXX`, `HOSTCFLAGS`, `HOSTLDFLAGS` and
`JOBS` when needed. Firmware is built outside the source tree.

```sh
git clone --branch courbet https://github.com/nullptrinc/moonboot.git
cd moonboot
tools/moonboot/build-courbet.sh out/diagnostic /path/to/sm7150-xiaomi-courbet.dtb
```

The default **diagnostic** build starts USB fastboot without booting another OS.
It includes the same panel handoff, system picker and splash commands as the
permanent build. The result is `out/diagnostic/u-boot.bin` with its control DTB.

## Device-specific permanent environment

`board/qualcomm/courbet-permanent.env.example` documents the working loading
logic. It contains example geometry and explicit placeholders, not an installable
profile. Review all of the following against the intended phone and backups:

- Logical partition metadata hash and the `super` geometry.
- The Linux extent offset/length and its Android partition GUID.
- The preserved Android payload's offset, block count and SHA256.
- The boot partition capacity and the U-Boot/Android payload boundaries.

All block counts used by the U-Boot environment are in the UFS device's **4096-byte
logical blocks**. The Linux `dm-mod.create` mapping uses **512-byte sectors**.
They are deliberately different units.

Store the reviewed profile outside the repository, then pass it explicitly:

```sh
tools/moonboot/build-courbet.sh out/permanent /path/to/sm7150-xiaomi-courbet.dtb \
    permanent /private/path/courbet.env
```

The builder rejects unresolved placeholders. It copies the reviewed environment
into its output directory. Avoid committing output directories or private
profiles. No repartitioning or userdata-writing tool is part of MoonBoot.

## Package using the phone's own stock boot backup

The packager accepts the uncompressed `u-boot.bin` and a stock courbet Android
v2 boot image. It preserves that image's ramdisk, Android DTB, addresses, command
line and OS version fields in the outer RAM-boot image.

```sh
python3 tools/moonboot/package-courbet.py \
    --u-boot out/diagnostic/u-boot.bin \
    --stock-boot /private/path/pixelos-boot-backup.img \
    --output out/diagnostic/boot.img
```

For a reviewed permanent layout, it can additionally assemble a complete boot
partition **file** containing the unchanged trimmed Android payload at 32 MiB:

```sh
python3 tools/moonboot/package-courbet.py \
    --u-boot out/permanent/u-boot.bin \
    --stock-boot /private/path/pixelos-boot-backup.img \
    --output out/permanent/ram-boot.img \
    --dualboot-output out/permanent/dualboot.img \
    --partition-size 0x8000000 --android-offset 0x2000000
```

The adjacent JSON manifest records sizes and hashes, including the unchanged
Android tail. Existing outputs are never overwritten. The outer image and tail
must fit without overlapping. This tool does not install the result.

## Display and USB diagnostics

`lunarui splash`, `lunarui menu [seconds]` and `lunarui error` render the UI.
A negative timeout keeps the picker open. Volume changes selection, power
confirms, and any input cancels automatic boot. Menu boot actions are the
environment's `lunar_ufs` and `android_ufs` commands.

The USB fastboot diagnostics retain `oem run:<command>` and recorded console
access. `fastboot oem console clear` clears the console recording. These are
development interfaces for an unlocked phone.

The panel path is gated by `lunar,courbet-command-mode` in MoonBoot's private
framebuffer node. It retains panel power and PHY state, resets the inherited DSI
command engine, transmits the Linux-matching DSC PPS, and triggers a frame only
after framebuffer cache maintenance and non-empty damage.

Linux must take ownership of the panel at handoff. Project Lunar's existing
Linux startup performs a full DRM panel power cycle, keeps the splash during
service startup, then reveals the login console. That Linux startup service is
maintained with the OS, not in this U-Boot tree.

## UI sources and host preview

The generated `cmd/lunar-ui/assets.h` is committed, so firmware builds need no
image or font tools. To regenerate it from the supplied logo and fonts:

```sh
python3 tools/moonboot/generate-assets.py
cc -O2 tools/moonboot/preview.c -o out/preview
out/preview 0 > out/lunar.ppm
out/preview 1 > out/android.ppm
out/preview splash > out/splash.ppm
```

Every text label is a whole-line alpha texture. This preserves the confirmed
baseline alignment and glyph spacing. Logo and text data use lossless RLE.
