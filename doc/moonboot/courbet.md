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

## Fast Start

The permanent courbet profile runs `lunarui fast` after the splash and
storage scan. Hold either volume key during the one-second polling window
to show the existing ten-second OS picker. Release the opening keys before
navigating. Without a volume press the splash stays up and Lunar starts
through the usual `lunar_ufs` A/B and fallback logic. Power alone does
not open the menu. If a volume device is missing, show the picker.

DeepCharge runs before the splash. A qualified Power wake also reaches
Fast Start. Inspect `/proc/device-tree/chosen/lunar,start` in Lunar for
`fast`, `volume-menu` or `keys-unavailable`.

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

## Lunar A/B and boot cause

The courbet configuration includes the BCB slot command. The device profile
selects whether it is used. On 4096-byte UFS blocks the control record begins
2048 bytes into the block. The A/B code preserves bytes outside that record
during updates and rejects short reads and writes.

Before preboot, MoonBoot samples PM6150 PON and warm-reset latches. It exports
`lunar_boot_source` as `button`, `charger`, `reset` or `unknown`.
On courbet the kernel receives the source as a string under
`/proc/device-tree/chosen/lunar,boot-source`. Available raw latches are hex
strings in `lunar,pon-reason` and `lunar,warm-reason` alongside it.
A warm reset takes precedence over a stale cold-start reason. Connecting a
cable to an already running device does not change this snapshot.

Run the host classification test from the MoonBoot checkout.

```sh
cc -Iarch/arm/mach-snapdragon tools/moonboot/courbet-pon-test.c -o /tmp/courbet-pon-test
/tmp/courbet-pon-test
```

## DeepCharge on courbet (experimental)

Use the permanent build command above with `DEEPCHARGE=1` and a separate
output directory. Default builds omit this command. Pair the experiment
with the optional Lunar `lunar-deepcharge` package only on the matching
courbet layout. Its rc0 stop hook writes a 4096-byte record to a verified
empty last block of the dedicated 1 MiB lunar_misc (LBA 255 relative to
the partition), containing LUNARDC1, little-endian CRC32 of the magic
and zero padding. No writes on rc6. The hook checks USB online during
shutdown. An unplug between the final check and actual power-off can
leave a stale intent until the next boot. Never reuse this reservation
for a different layout. Do not deploy the hook without the matching
loader.

Preboot scans SCSI before any MoonBoot splash. A valid marker is cleared
and read back even on button/reset boots. Only USB PON 10 with warm 00
may enter. No marker, an invalid record, an unexpected board or an
unsupported setup falls back to Fast Start. Power held for 1200 ms
continues to lunar_ufs. An absent USBIN for 250 ms takes priority, with
a final sample before PSCI SYSTEM_OFF. Brief reconnects cancel detach.
The framebuffer is black while waiting. The panel rails and earlier
XBL/ABL display activity are outside this implementation.

The opt-in build fixes the v5 owner table offset and single-byte
transactions. Both PMIC IRQ owners are checked against the live map.
PM6150 PON bit 0 and USBIN bit 4 feed PDC pin 1 and GIC INTID 513.
Interrupts stay masked at the CPU. Pending group 1 events wake the PE
without taking an exception. The APSS watchdog bark (INTID 32) provides
a periodic service wake because the local timer stops in collapse.
The watchdog bite remains armed. The session requires an active watchdog,
EL1h on CPU0, an accessible GICv3 system register interface, affinity
routing and available IRQ lines. It does not change charger policy.

The requested state is PSCI CPU_SUSPEND 0x40000003 (CPU0 collapse).
The EL1 resume stub uses the identity mapping and PSCI context pointer.
No cluster or AOSS collapse, DDR self-refresh or UFS power-down is claimed.
A PSCI refusal selects WFI. On boot inspect the string
`/chosen/lunar,dc-result` and big-endian u32 properties `lunar,dc-resumes`,
`lunar,dc-wfi` and `lunar,dc-aborted`. Only the first counter records
returns via the resume stub. A positive count alone does not measure power.

On 2026-12-13 the courbet trial booted Lunar B normally without an intent.
With a manually staged one-shot record and USB attached, the next boot
reported PON 0x10, warm 0, dc-result power-key, 10 resume-stub returns,
zero WFI fallbacks and zero aborted suspends. The full lunar_misc hash
matched the pre-test backup after boot. This verifies CPU resume on this
unit. Battery current and the individual IRQ wake sources were not measured.

The second trial used the installed K39 hook on Lunar B and normal poweroff.
The screen stayed black through detach. After cable insertion the USB gadget
returned with a new Linux boot ID, charger PON 0x10, warm 0, no dc-result
and unchanged boot and lunar_misc hashes. This is consistent with cold
power-on after detach. Rail shutdown was not independently instrumented.

Before regular use validate on a recoverable test device with serial
logging, independent current/temperature monitoring and a known-good
boot backup. Check ordinary boot without intent first. Then confirm
several watchdog periods, a short press, a sustained press and a
separate unplug trial. Check the original boot reason, resume counters,
screen, power draw, charging termination and a fresh cable insertion.
The shared boot partition is not protected by Lunar rootfs A/B fallback.
An unsupported interrupt or resume path can hang or reboot the device.

Host tests from the MoonBoot checkout:

```sh
cc -Wall -Wextra -Werror -Iarch/arm/mach-snapdragon tools/moonboot/courbet-deepcharge-test.c -o /tmp/courbet-dc-test
/tmp/courbet-dc-test
python3 ../newlunix/research/pm6150/test-deepcharge-intent.py
```

### Measuring DeepCharge

Enable CONFIG_COURBET_DC_TRACE in the DeepCharge build for diagnostics.
After exiting by holding Power, copy the binary property from Lunar
and decode it on the host.

```sh
ssh root@172.16.42.1 'cat /proc/device-tree/chosen/lunar,dc-trace-v1' > trace.bin
python3 tools/moonboot/courbet-trace.py trace.bin
```

Record zero is the entry baseline. Subsequent records are captured before
returning to sleep after PSCI resume. The first 32 records are retained
in RAM. Cable removal powers off and loses this trace. Each record contains
12 big-endian cells in order: timer ms, resume count, QGauge subtype,
average voltage and current, instantaneous voltage and current, charger
state, charge enable register, input current limit register, ADC5 USB_IN_I
and USB_IN_V_16. Register values are raw. Errors are negative errno cells.
The decoder uses the Lunar convention of positive current into the cell
and assumes SMB5 buck mode for USB measurements.

QGauge averages have their own integration window. USB ADC conversions
run with the CPU awake. Use a logging inline meter for time-integrated
input energy over the whole sleep interval. The input current limit and
the USB power contract are not measurements of power consumption.
