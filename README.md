# MoonBoot

Project Lunar's U-Boot downstream for the Xiaomi Mi 11 Lite 4G (`courbet`).

The `courbet` branch starts at the **hardware-tested U-Boot 2026.01-rc3** base
`f8c04469e8284aa2f1691a30aa3b7dc59fa0b8cd` from `sm7150-mainline/u-boot`.
The repository's `main` branch keeps its original upstream state.

MoonBoot supplies:

- A graphical Lunar / Android picker, volume-key navigation, power-key selection,
  and a cancellable ten-second default boot timer.
- A centered Project Lunar splash, with whole-line text textures and bundled font
  sources; no runtime TTF rendering.
- Courbet's DSC panel handoff and frame refresh after framebuffer cache flushing.
- Preservation of ABL's original Android DTB and command line for chainloading.
- Hash-checked UFS loading for the reviewed Lunar and Android layout.
- Standalone build, control-DTB conversion, host preview, asset generation and
  Android v2 `boot.img` packaging tools.

<img src="doc/moonboot/menu.png" alt="Lunar / Android picker" width="210">
<img src="doc/moonboot/splash.png" alt="Project Lunar boot splash" width="210">

See [the courbet build and packaging guide](doc/moonboot/courbet.md) and
[validation notes](doc/moonboot/validation.md).

The builder and packager produce files only. They never flash a phone or change
its partitions. A permanent build requires an independently reviewed environment
for that phone's existing storage layout. No Android firmware, user data or
device-specific deployment profile is included here.

Source files retain their SPDX licenses. Liberation Sans and its license are
included under `tools/moonboot/assets/fonts/`. The emblem is the supplied Project
Lunar branding asset. The original [U-Boot README](README) is retained.
