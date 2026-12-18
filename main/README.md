# Vader 5 Pro main MCU · 7.2.2.8

**Work in progress.** The ELF contains only reconstructed sections.
Do not flash it. [imports.ld](imports.ld) names entry points still outside
the build. The factory image is only needed for comparison.

From this directory on Linux x86-64, with GNU Make and Python 3.10+ installed,

```sh
(
  set -e
  gcc=xpack-arm-none-eabi-gcc-12.3.1-1.2-linux-x64.tar.gz
  url=https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download
  curl -fL "$url/v12.3.1-1.2/$gcc" -o ../../gcc.tar.gz
  echo "771dfb9d10e7339ac40f3a32be9cd287405c537ca0bf16e1dbf6fa6f1fc1dd2a  ../../gcc.tar.gz" | sha256sum -c -
  mkdir ../../gcc12
  tar -xzf ../../gcc.tar.gz -C ../../gcc12 --strip-components=1
  export PATH="$PWD/../../gcc12/bin:$PATH"
  ef=45d22e238adbabb4a070835fcf0c05673b35ec71
  curl -fL "https://codeload.github.com/armink/EasyFlash/tar.gz/$ef" -o ../../ef.tar.gz
  echo "bf5909d9714aa15f039a8680059969000d221a482a70c29380fd9187f4892189  ../../ef.tar.gz" | sha256sum -c -
  mkdir ../../EasyFlash
  tar -xzf ../../ef.tar.gz -C ../../EasyFlash --strip-components=1
  make -j4
  file=OTA_F5_MH2113_Refactor_V7228_1130.bin
  curl -fL "https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/$file" -o "../../$file"
  make compare
)
```

Use `CROSS=/path/to/bin/arm-none-eabi-` and `REFERENCE=/path/to/image.bin`
for other locations. With Unicorn 2.1.4 installed, `make check` also runs the
rebuilt routines on simulated inputs.

The reset vector points at 0x08010000. Startup copies 0x43a8 bytes from
0x080361e0 to SRAM at 0x20000000, including executable code. The build
links the Cortex-M3 soft-float variants of libgcc and Newlib Nano.

The [OpenFlydigi replay notes](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the reference image and initial command and mapping entry points.
