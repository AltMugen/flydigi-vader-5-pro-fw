# Building

The two Telink images need the Telink B80 SDK and Telink's TC32 compiler, which
exists for Linux x86-64 and Windows x86-64 only. The main MCU's image needs Arm
GCC, ST's peripheral library and EasyFlash. Its setup covers Linux x86-64; on
Windows, build it in WSL. All three need GNU Make, a POSIX shell and a host C
compiler. Python is needed for the tests, not for the images.

Keep the checkout in a path without spaces.

## Setup

[tools/toolchain.env](../tools/toolchain.env) pins the SDK revision, the
compiler archives and their SHA-256, and
[main/tools/setup.sh](../main/tools/setup.sh) does the same for the main MCU.
The setup scripts download exactly those, check them and unpack them into
`work/toolchain`, which git ignores. Running a script again keeps what is
already there.

### Linux

```sh
sudo apt install build-essential git curl xz-utils python3-venv
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
tools/setup.sh
make -j4 images
```

### Windows

These steps build the two Telink images. For all three, follow the Linux steps
in WSL.

Install [Git for Windows](https://git-scm.com/download/win) first. It supplies
the shell the Makefile runs its commands in. Then, in PowerShell:

```powershell
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
.\tools\setup.ps1
.\make.ps1 -j4 both
```

`setup.ps1` also installs [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw)
for GNU Make, the host compiler and clang-tidy. Pass
`-NoHostTools` to skip it when those are already on `PATH`.

`make.ps1` puts these tools and Git's shell on `PATH` for one run of make and
passes its arguments on. Everywhere this documentation says `make`, use
`.\make.ps1` on Windows.

### What the setup does

| Step | Result |
| --- | --- |
| Download the SDK at the pinned revision | `work/toolchain/sdk/3.6.1` |
| Check `libdriver_b80.a` against the pinned hash | The images link this library as shipped |
| Set `PACKAGE_TYPE` to `FLASH_PACKAGE` in the SDK's `calibration.h` | Both chips are the flash package of the B80. The SDK defaults to OTP |
| Download and check the TC32 compiler | `work/toolchain/tc32/bin` |
| Linux: download and check Arm GCC 12.3.1, EasyFlash and STM32F10x StdPeriph 3.5.0 | `gcc12`, `EasyFlash` and `STM32F10x` in `work/toolchain` |
| Windows: download and check LLVM-MinGW | `work/toolchain/llvm-mingw` |

`make doctor` reports whether each piece is in place and what to do about one
that is not. It does not change anything.

## Build

| Command | Result |
| --- | --- |
| `make -j4 images` | All three images |
| `make main` | `out/main/main.bin` |
| `make -j4 both` | `out/controller/F5-RF-dev.bin` and `out/dongle/F5-Dongle-dev.bin` |
| `make controller`, `make dongle` | One Telink image |
| `make -j4 dist` | The files of a release in `out/dist`: the three images, their checksums and the licenses |
| `make inspect TARGET=dongle` | Also a disassembly `.lst` and `symbols.txt` in the build directory |
| `make clean` | Removes the build directories of all three images and `out/dist` |

`main/` has a Makefile of its own, which the targets above run. `make` inside
`main/` works too and puts its output into `main/out`.

The last line of a Telink build prints the size and CRC of the image. `make help`
lists every target.

[tools/image-crc.c](../tools/image-crc.c) turns the linked binary into the
image on the host: it pads the binary to 16 bytes, writes the final length
into the boot header and appends a CRC-32. The main MCU's image is the linked
binary as it is.

## Settings

| Variable | Default | Meaning |
| --- | --- | --- |
| `TARGET` | `controller` | The Telink image a per-target goal works on, or `dongle` |
| `OUT` | `out` | Where the build directories go. Use a fresh one after changing the SDK or compiler |
| `F5_TOOLS` | `work/toolchain` | Where the setup scripts installed the tools |
| `F5_SDK` | `$(F5_TOOLS)/sdk/3.6.1` | SDK root |
| `F5_BIN` | `$(F5_TOOLS)/tc32/bin` | Directory that holds `tc32-elf-gcc` |
| `HOSTCC` | `cc` | Host C compiler |
| `PYTHON` | `work/venv` if it exists, else `python3` | Interpreter for the tests |
| `CLANG_TIDY` | the bare name | Linter |
| `CLANG_FORMAT` | the one in `work/venv` | Formatter. One named here is used whatever its version |

Put settings of your machine into `local.mk` next to the Makefile. Git ignores
it and the Makefile reads it first. To use tools you already have elsewhere:

```make
F5_TOOLS := ../my-tools
```

`F5_TOOLS` can also be set in the environment before running a setup script,
which then installs there and prints the line for `local.mk`.

## Python for the tests

```sh
make venv
```

This creates `work/venv` with the two packages in
[tests/requirements.txt](../tests/requirements.txt) and the version of
clang-format that [tools/toolchain.env](../tools/toolchain.env) names. The
tests, `make format` and `make format-check` use it from then on. Python 3.10 or
later is required; on Debian and Ubuntu install `python3-venv` first. [Testing](testing.md) describes the targets.

## Editors

`make compile-commands` writes `compile_commands.json` for clangd, clang-tidy
and CLion. TC32 is not a clang target, so the entries describe the sources as
Thumb code with the layout options of the real build. Findings about code
generation therefore do not apply.

Sources in `common/` are compiled into both images with different defines.
`TARGET` selects which of the two the editor sees them as:

```sh
make compile-commands TARGET=dongle
```

CLion opens the checkout as a Makefile project and picks up `local.mk` like
any other run of make.

## Releases

GitHub Actions builds and tests all three images for every pull request and
every push to `master`. [ci.yml](../.github/workflows/ci.yml) runs the tests and
the linters as well and keeps `out/dist` as an artifact of the run.

Pushing a tag that starts with `v` runs the same checks and then publishes
`out/dist` as a release, see [release.yml](../.github/workflows/release.yml):

```sh
git tag -s v1.0.0 -m "v1.0.0"
git push origin v1.0.0
```

A tag with a hyphen, such as `v1.1.0-rc.1`, becomes a pre-release. The download
links in the README follow the latest release that is not one. Try the images of
a commit on the hardware before tagging it, and write the run into the
[log](hardware-checklist.md#log): CI only runs the emulator.

## Moving to another SDK or compiler

Change the version, revision, addresses and hashes in
[tools/toolchain.env](../tools/toolchain.env), run the setup script and build
into a fresh `OUT`. [tests/test_image.py](../tests/test_image.py) checks the
SDK version string inside the image, and the whole suite should pass before
the change is kept.
