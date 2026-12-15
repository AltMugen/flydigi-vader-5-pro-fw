# Flydigi Vader 5 Pro firmware

These C sources reproduce two Telink B80 factory images byte for byte, including
known bugs. The controller build covers only the radio processor.

| Target | Version | Build | Output |
| --- | --- | --- | --- |
| [Controller radio](controller/) | 1.0.4.8 | `make controller` | `out/controller/F5-RF-1048.bin` |
| [USB receiver](dongle/) | 0.4.8.5 | `make dongle` | `out/dongle/F5-Dongle-0485.bin` |

## Quick start on Linux x86-64

With the SDK and compiler installed, run **`make -j4 both`**. Two lines ending
in `.bin: OK` confirm that both SHA-256 hashes match the factory releases.
The build runs without hardware, Python or factory files.

For a fresh Debian or Ubuntu setup, start in an empty directory with no spaces
in its path. The commands install the SDK and compiler next to the checkout.

```sh
sudo apt install build-essential git curl xz-utils
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git &&
cd flydigi-vader-5-pro-fw &&
(
  set -e
  rev=348c538f726e5e8322d531a9d5f2b3400906e1a2
  curl -fL "https://codeload.github.com/telink-semi/tc_platform_sdk/tar.gz/$rev" -o ../sdk.tar.gz
  curl -fL https://doc.telink-semi.cn/tools/vsc/linux/toolchains/tc32_130_Linux.tar.xz -o ../tc32.tar.xz
  echo "2e0b68634c6eca40f660b934665506f6295b03a8fc3c0019aaca19e620de0b59  ../tc32.tar.xz" | sha256sum -c -
  mkdir ../tc_platform_150 ../toolchain
  tar -xzf ../sdk.tar.gz -C ../tc_platform_150 --strip-components=1
  sed -i '/^#define PACKAGE_TYPE/s/OTP_PACKAGE/FLASH_PACKAGE/' \
    ../tc_platform_150/demo/vendor/common/B80/calibration/calibration.h
  tar -xJf ../tc32.tar.xz -C ../toolchain
  make -j4 both
)
```

For custom paths, set `F5_SDK` to the Telink SDK 1.5.0 root with `FLASH_PACKAGE`
selected and `F5_BIN` to the directory containing `tc32-elf-gcc` 4.5.1.tc32-elf-1.5.
On Windows with the tools installed, run `.\make.ps1 -j4 both`.

## Optional checks

- [`make verify`](RECONSTRUCTION.md#factory-images) compares both binaries and the SDK linker script.
- [`make check-both`](RECONSTRUCTION.md#regression-tests) runs clean builds, emulator tests and link tests.
- [Working on changes](RECONSTRUCTION.md#working-on-changes) covers modified builds and byte comparisons.
