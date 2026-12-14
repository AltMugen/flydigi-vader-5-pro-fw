# Flydigi Vader 5 Pro RF firmware

This C reconstruction of **1.0.4.8** targets the Telink B80 radio in the controller.
It reproduces all **27,380 bytes** of `OTA_F5_8208_V1048_1130.bin`, including the original behavior and bugs.

## Build

Use GNU Make, a POSIX shell, `sha256sum` and a host C99 compiler.
Set these paths if your tools are elsewhere.

| Variable | Dependency | Default |
| --- | --- | --- |
| `F5_SDK` | [Telink SDK 1.5.0](https://github.com/telink-semi/tc_platform_sdk/tree/348c538f726e5e8322d531a9d5f2b3400906e1a2) | `../tc_platform_150` |
| `F5_BIN` | TC32 GCC 4.5.1-tc32-1.3 and binutils | `../toolchain/tc32/bin` |

Set `PACKAGE_TYPE` to `FLASH_PACKAGE` in the SDK’s
`demo/vendor/common/B80/calibration/calibration.h`.

Run `make -j6 exact` or `.\make.ps1 -j6 exact` on Windows.
The build needs neither Python nor the original firmware. It checks the SHA-256 of
`out/make-exact/F5-RF-1048.bin` against the following value.

```text
b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec
```

The Makefile uses the [B80 RF demo flags](https://github.com/telink-semi/tc_platform_sdk/blob/348c538f726e5e8322d531a9d5f2b3400906e1a2/project/tlsr_tc32/B80/.cproject#L1710-L1728)
and the unmodified SDK `boot.link`. Only `pm.o` is rebuilt in the driver archive.
The library build adds `-fno-inline` to reproduce the SDK's local copies of `clock_time` and `irq_disable`.
Names and object order were inferred. Renaming a variable can change the binary layout.

## Verify

`make check` also needs Python, Unicorn, Capstone and `../OTA_F5_8208_V1048_1130.bin`.
It compares the linked image with the original, tests selected routines in emulation
and repeats the build in a clean directory. These checks run offline and do not validate modified firmware on hardware.
