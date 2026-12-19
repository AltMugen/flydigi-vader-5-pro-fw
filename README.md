# Flydigi Vader 5 Pro firmware

Development sources for the two Telink B80 chips of the Vader 5 Pro: the radio
processor inside the controller and the USB receiver. The main processor of the
controller is not part of this project.

The [reconstruction-v1 tag](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/tree/reconstruction-v1)
reproduces the factory images byte for byte and includes the factory comparison
and Ghidra tools. This branch starts from that code and no longer matches them.

| Target | Based on | Build | Output |
| --- | --- | --- | --- |
| [Controller radio](controller/) | 1.0.4.8 | `make controller` | `out/controller/F5-RF-dev.bin` |
| [USB receiver](dongle/) | 0.4.8.5 | `make dongle` | `out/dongle/F5-Dongle-dev.bin` |

Both images still report the factory version numbers.

## Changes from the factory firmware

- Built with Telink SDK 3.6.1 and its driver library as shipped. The factory
  images use SDK 1.5.0.
- Radio and USB packet lengths are bounded, and an update cannot write outside
  its flash slot.
- State shared between interrupts and the main loop is read and cleared with
  interrupts off: radio frames, key and mouse reports, and the receiver's reply.
- Reports to the main processor are queued instead of overwriting the one
  being sent.
- A report that finds its USB endpoint busy is sent on the next pass instead of
  being dropped.
- Code and state the factory images carried without using are removed. Registers,
  pins and timing constants have names.
- The build uses `-Wall -Wextra -Werror` and clang-tidy.

## Status

Both images run on one controller and one receiver: input, rumble,
the radio link, power from battery and repeated updates over USB. Nothing else has been tested,
and power consumption has not been measured.

**Flashing is at your own risk.** The only way to install or replace an image
is the update over USB that the image itself provides. The boot ROM starts the
first slot that carries a valid marker and has no fallback, so an image that
starts but cannot run its USB update can only be replaced with a Telink
programmer. Programming through USB D+ is left enabled but has not been tried
on these devices.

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
