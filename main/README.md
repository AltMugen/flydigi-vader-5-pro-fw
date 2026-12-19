# Vader 5 Pro main MCU · 7.2.2.8

This reconstruction builds the 218,504-byte factory image from source.
The build and tests run offline after setup. The reconstruction is untested on
hardware.

On Linux x86-64, install GNU Make, curl, tar and sha256sum. Run from `main/`.

```sh
sh tools/setup.sh
export PATH="$PWD/../../gcc12/bin:$PATH"
make -j4 verify
```

`verify` checks the SHA-256 of **`out/main.bin`**, including the gap between the
vectors and the reset handler. To compare directly, download the official file and run `make compare`.

```sh
file=OTA_F5_MH2113_Refactor_V7228_1130.bin
curl -fL "https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/$file" -o "../../$file"
make compare
```

Run `make check` with Python 3.10+ and `unicorn==2.1.4` for the emulator tests.
Override `PYTHON`, `CROSS`, `MH_CC`, `ST_DIR`, `EF_DIR` or `REFERENCE` as needed.

Setup installs Arm GCC 12.3.1, STM32F10x StdPeriph 3.5.0 and EasyFlash next to
the checkout. GCC 10.3.1 builds the [MH21xx PLL helper](driver/pll.c).
Existing directories are reused. [OpenFlydigi](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the image URL, initial entry points and independent GPA6 protocol checks.
