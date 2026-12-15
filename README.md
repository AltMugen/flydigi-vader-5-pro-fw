# Flydigi Vader 5 Pro firmware

These C sources reproduce two Telink B80 factory images byte for byte,
including the original bugs. The controller build covers its radio processor only.

| Target | Version | Command | Output | Bytes |
| --- | --- | --- | --- | ---: |
| [Controller radio](controller/) | 1.0.4.8 | `make -j4 controller` | `out/controller/F5-RF-1048.bin` | 27,380 |
| [USB receiver](dongle/) | 0.4.8.5 | `make -j4 dongle` | `out/dongle/F5-Dongle-0485.bin` | 27,028 |

## Quick start on Linux x86-64

You can build both images without hardware, factory files or Python.
On Debian or Ubuntu, run `sudo apt install build-essential git curl xz-utils`.
Start in an empty directory with no spaces in its path. The SDK and compiler
will sit next to the checkout.

```sh
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
```

Run this once from the repository root to get Telink SDK 1.5.0, select the
B80 flash package and verify the TC32 compiler before extracting it.

```sh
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

Look for a line ending in `.bin: OK` for each image. This confirms its SHA-256
matches the factory release. Rebuild with `make -j4 both`. On Windows with
the tools installed, use `.\make.ps1 -j4 both`.

For existing installations, set `F5_SDK` to the SDK root with `FLASH_PACKAGE`
selected and `F5_BIN` to the directory containing `tc32-elf-gcc`
(`4.5.1.tc32-elf-1.5`). After switching SDKs or compilers, use a fresh
output directory with `make -j4 OUT=out/clean both`.

## Optional checks

To compare both builds byte for byte with the [factory images](RECONSTRUCTION.md#factory-images)
and check the SDK linker script, run from the repository root.

```sh
base=https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02
for file in OTA_F5_8208_V1048_1130.bin OTA_F5_Dongle_V0485_1130.bin; do
  curl -fL "$base/$file" -o "../$file"
done
make -j4 verify
```

If you already have the files, set `CONTROLLER_REFERENCE` and `DONGLE_REFERENCE`
to their paths and run `make -j4 verify` directly.

To run the offline emulator tests, clean rebuilds and controller–receiver
tests, use both factory files and Python 3.10+ with `venv` (install
`python3-venv` on Debian or Ubuntu).

```sh
python3 -m venv work/venv
work/venv/bin/python -m pip install -r tests/requirements.txt
make -j4 PYTHON=work/venv/bin/python check-both
```

See the [reconstruction notes](RECONSTRUCTION.md) for the memory layout,
[report flow](RECONSTRUCTION.md#how-reports-travel) and
[how to compare a modified build](RECONSTRUCTION.md#working-on-changes).
