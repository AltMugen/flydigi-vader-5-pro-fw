# Flydigi Vader 5 Pro firmware

Two C reconstructions target the Telink B80. The controller build covers its
radio processor. The dongle build covers the USB receiver. Both reproduce the
complete factory image, including the header, alignment, CRC and original bugs.

| Target | Version | Command | Output | Bytes |
| --- | --- | --- | --- | ---: |
| [Controller radio](controller/) | 1.0.4.8 | `make -j4 controller` | `out/controller/F5-RF-1048.bin` | 27,380 |
| [USB receiver](dongle/) | 0.4.8.5 | `make -j4 dongle` | `out/dongle/F5-Dongle-0485.bin` | 27,028 |

## Build

Use GNU Make, a POSIX shell, a host C99 compiler and `sha256sum`. The two
targets share the SDK and compiler. Set these variables if your paths differ.

| Variable | Dependency | Default |
| --- | --- | --- |
| `F5_SDK` | [Telink platform SDK 1.5.0](https://github.com/telink-semi/tc_platform_sdk/tree/348c538f726e5e8322d531a9d5f2b3400906e1a2) | `../tc_platform_150` |
| `F5_BIN` | [TC32 GCC and binutils for Linux](https://doc.telink-semi.cn/tools/vsc/linux/toolchains/tc32_130_Linux.tar.xz) | `../toolchain/tc32/bin` |

Set `PACKAGE_TYPE` to `FLASH_PACKAGE` in the SDK's
`demo/vendor/common/B80/calibration/calibration.h`. Verify the Linux compiler
archive before extracting it. The file `tc32_130_Linux.tar.xz` is 15,498,404
bytes with SHA-256
`2e0b68634c6eca40f660b934665506f6295b03a8fc3c0019aaca19e620de0b59`.
The compiler in this archive reports `4.5.1.tc32-elf-1.5`.

Build both targets from the repository root.

```sh
make -j4 both
```

Each named target checks its SHA-256. No factory images, Python packages,
captures or decompiler are needed to build. The Windows wrapper accepts
the same targets, for example `.\make.ps1 -j4 both`.

The original `make exact` command still builds and verifies the controller.
Its output directory moved from `out/make-exact` to `out/controller`.
Use `make TARGET=dongle exact` for the receiver. Use a new output root
for a clean build after changing toolchains or SDKs.

```sh
make -j4 OUT=out/clean both
```

## Verify

For a byte comparison, place the two factory files next to the checkout or
specify their paths with `CONTROLLER_REFERENCE` and `DONGLE_REFERENCE`.

| Reference | Expected SHA-256 |
| --- | --- |
| [OTA_F5_8208_V1048_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) | `b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec` |
| [OTA_F5_Dongle_V0485_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) | `3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519` |

`make -j4 verify` checks both digests and compares each output to its
reference with `cmp`. It also compares `boot.link` to the SDK copy.

### Regression tests

Use Python 3, Unicorn 2.1.4 and Capstone 5.0.9 for the optional test suites.

```sh
make -j4 check                 # controller
make -j4 TARGET=dongle check   # USB receiver
make -j4 check-both            # both suites
```

Each suite identifies every linked range using the ELF and linker map,
checks the header, padding and CRC, and verifies that changing one byte
invalidates the entire affected range. It then rebuilds the selected target
from just its sources and the shared files in a clean directory. The test
compares complete object files, including symbols and relocations.

The receiver tests exercise DMA slot rotation, pairing, EF forwarding,
a busy USB endpoint, command retries and timer wraparound. The tests use
synthetic inputs and emulated registers. They do not measure peripheral
timing or flash a device.

## Project layout

- [controller/target.mk](controller/target.mk) and [dongle/target.mk](dongle/target.mk)
  select the application, drivers, object order and expected digest. Each build
  has its own objects, dependencies and driver archive.
- [common/](common/) contains the wire formats, USB control and descriptors,
  queues, desktop reports, update handling, radio helpers and CRC code.
  The two applications keep separate entry points, interrupt handlers,
  radio state machines and USB output settings.
- [driver/pm.c](driver/pm.c) replaces only `pm.o` in the SDK driver archive.
  [tools/image-crc.c](tools/image-crc.c) packages the linked image on the host.

Both configurations use the [B80 RF demo flags](https://github.com/telink-semi/tc_platform_sdk/blob/348c538f726e5e8322d531a9d5f2b3400906e1a2/project/tlsr_tc32/B80/.cproject#L1710-L1728),
SDK startup and unmodified [boot.link](boot.link). The PM build adds
`-fno-inline`. Five receiver data files use `-fno-toplevel-reorder` to keep
their declaration order. The linker rounds the RAM code size up to 256 bytes,
placing flash code at 0x2200 for the controller and 0x2000 for the receiver.

The source organization, names and some buffer capacities are inferred.
The `reserved_*` fields account for unidentified RAM. Even a change to a
COMMON symbol name can change the final layout.
