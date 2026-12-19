# Flydigi Vader 5 Pro firmware

Development sources for the Telink B80 controller radio and USB receiver.
The controller build covers only the radio processor. Both builds are
experimental and have only been tested offline.

The [reconstruction-v1 tag](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/tree/reconstruction-v1)
reproduces the original images byte for byte and includes the factory comparison
and Ghidra tools.

| Target | Based on | Build | Output |
| --- | --- | --- | --- |
| [Controller radio](controller/) | 1.0.4.8 | `make controller` | `out/controller/F5-RF-dev.bin` |
| [USB receiver](dongle/) | 0.4.8.5 | `make dongle` | `out/dongle/F5-Dongle-dev.bin` |

## Quick start on Linux x86-64

With the SDK and compiler installed, run **`make -j4 both`**. The build
needs a host C compiler and runs without Python, hardware or factory files.

For a fresh Debian or Ubuntu setup, start in an empty directory with no spaces
in its path. The commands install the SDK and compiler next to the checkout.

```sh
sudo apt install build-essential git curl xz-utils
git clone -b firmware-dev https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git &&
cd flydigi-vader-5-pro-fw &&
(
  set -e
  rev=560fb334878028136150abfa3738a5af682349a7
  curl -fL "https://codeload.github.com/telink-semi/tc_platform_sdk/tar.gz/$rev" -o ../sdk.tar.gz
  curl -fL https://doc.telink-semi.cn/tools/vsc/linux/toolchains/tc32_130_Linux.tar.xz -o ../tc32.tar.xz
  echo "2e0b68634c6eca40f660b934665506f6295b03a8fc3c0019aaca19e620de0b59  ../tc32.tar.xz" | sha256sum -c -
  mkdir ../tc_platform_361 ../toolchain
  tar -xzf ../sdk.tar.gz -C ../tc_platform_361 --strip-components=1
  sed -i '/^#define PACKAGE_TYPE/s/OTP_PACKAGE/FLASH_PACKAGE/' \
    ../tc_platform_361/demo/vendor/common/B80/calibration/calibration.h
  tar -xJf ../tc32.tar.xz -C ../toolchain
  make -j4 both
)
```

For custom paths, set `F5_SDK` to the Telink SDK 3.6.1 root with `FLASH_PACKAGE`
selected and `F5_BIN` to the directory containing `tc32-elf-gcc` 4.5.1.tc32-elf-1.5.
On Windows with the tools installed, run `.\make.ps1 -j4 both`.

## Offline checks

`make verify` checks the image headers, CRCs, memory layout, DMA buffers and
SDK linker script. Use Python 3.10+ and `python3-venv` for the full suite.

```sh
python3 -m venv work/venv
work/venv/bin/python -m pip install -r tests/requirements.txt
make -j4 PYTHON=work/venv/bin/python check-both
```

See [development notes](DEVELOPMENT.md) for the report paths, scheduler and known quirks.
