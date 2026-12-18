# Vader 5 Pro main MCU · 7.2.2.8

**Work in progress.** The ELF contains only reconstructed sections.
Do not flash it. [imports.ld](imports.ld) names entry points still outside
the build. The factory image is only needed for comparison.

On Linux x86-64, start here with GNU Make, curl, tar and Python 3.10+.
The setup script installs Arm GCC, STM32F10x StdPeriph 3.5.0 and EasyFlash
next to the checkout. GCC 12.3.1 builds the application. GCC 10.3.1 rebuilds
the [MH21xx PLL helper](https://github.com/mcu-cn/MH2103/tree/138510267bdf956201ee6375c268cf40fd06c5b5/lib)
from [C](driver/pll.c). Existing directories are reused.

```sh
sh tools/setup.sh
export PATH="$PWD/../../gcc12/bin:$PATH"
make -j4
file=OTA_F5_MH2113_Refactor_V7228_1130.bin
curl -fL "https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/$file" -o "../../$file"
make compare
```

Override `CROSS`, `MH_CC`, `ST_DIR`, `EF_DIR` or `REFERENCE` for custom paths.
With Unicorn 2.1.4 installed, `make check` also exercises the command
frames, factory profiles and clock tree.

The reset vector points at 0x08010000. Startup copies 0x43a8 bytes from
0x080361e0 to SRAM at 0x20000000, including executable code. The build
links the Cortex-M3 soft-float variants of libgcc and Newlib Nano.

The [OpenFlydigi replay notes](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the reference image and initial command and mapping entry points.
