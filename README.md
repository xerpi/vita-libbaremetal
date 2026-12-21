# PSVita bare-metal payload sample

## What's this?

This is a bare-metal payload sample that performs some hardware initialization, such as turning on the OLED display or HDMI controller, setting up a framebuffer, and reading the control buttons, among other things.

All the code in this project has been implemented by reverse engineering the PSVita OS and mimicking it to perform the required steps to carry out hardware initialization.

Simultaneously, I have also been updating and documenting [wiki.henkaku.xyz](https://wiki.henkaku.xyz/) with the findings obtained by reverse engineering the PSVita OS (such as register bits and initialization sequences).

## Instructions

**Compilation**:

* An ARM GCC cross compiler with C23 support, such as the
  [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)
  (`arm-none-eabi-gcc`). When that is not in the `PATH`, the
  [vitasdk](https://vitasdk.org/) one is used. Set `CROSS_COMPILE` to pick
  another, for example `make CROSS_COMPILE=/opt/arm/bin/arm-none-eabi-`.
* Build and install the library, then build the sample:
  ```
  make -C libbaremetal install
  make -C sample
  ```
  The library goes into the compiler's own target directory, for example
  `/usr/arm-none-eabi` or `$VITASDK/arm-vita-eabi`, where the compiler
  finds it. Set `PREFIX` to install it somewhere else.

**Installation**:

1. Copy `baremetal-sample.bin` to your PSVita
2. Run [vita-baremetal-loader](https://github.com/xerpi/vita-baremetal-loader)

**Memory card authentication**:

For the Memory card authentication to work, you will have to place the key used by [`rmauth_sm`'s command 0x2](https://wiki.henkaku.xyz/vita/Secure_Modules_Functions#rmauth_sm.self) in the `msif.c` file.

Check [this](https://wiki.henkaku.xyz/vita/Keys) for more information.

## Credits

Thanks to everybody who contributes to [wiki.henkaku.xyz](https://wiki.henkaku.xyz/) and helps reverse engineering the PSVita OS.

Specially the [Team Molecule](https://twitter.com/teammolecule) (formed by [Davee](https://twitter.com/DaveeFTW), Proxima, [xyz](https://twitter.com/pomfpomfpomf3), and [YifanLu](https://twitter.com/yifanlu)), [TheFloW](https://twitter.com/theflow0), [motoharu](https://github.com/motoharu-gosuto), and everybody at the [HENkaku](https://discord.gg/m7MwpKA) Discord channel.

## License

This project is licensed under the MIT License, see [LICENSE](LICENSE).

The debug font in `libbaremetal/src/font_data.c` comes from the
[PSPSDK](https://github.com/pspdev/pspsdk) and is under its BSD 3-Clause
license, see [LICENSES/PSPSDK.txt](LICENSES/PSPSDK.txt). Binaries that
include the font must reproduce that notice.

The `printf` family in `libbaremetal/external/printf` is
[eyalroz/printf](https://github.com/eyalroz/printf) v6.4.1, under the MIT
License, see [its LICENSE](libbaremetal/external/printf/LICENSE).

The FAT and exFAT file system in `libbaremetal/external/fatfs` is
[FatFs](https://elm-chan.org/fsw/ff/) R0.16 with its patch 2 by ChaN, under its BSD style
license, see [its LICENSE](libbaremetal/external/fatfs/LICENSE.txt). Its
`ffconf.h` holds the library's settings. With `FF_EXFAT_TWO_FATS` set, `ff.c`
also mounts exFAT volumes with two FATs. It uses the active FAT and
allocation bitmap, as the
[exFAT specification](https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification)
describes, and leaves the other copy alone.
