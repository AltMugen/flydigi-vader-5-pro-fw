# Building

The Telink images need the Telink B80 SDK and the TC32 compiler, the main MCU's image
Arm GCC, ST's peripheral library and EasyFlash. The setup scripts download pinned
versions of all of them into `work/toolchain` and check their hashes. Keep the
checkout in a path without spaces.

## Linux

x86-64 only, WSL included.

```sh
sudo apt install build-essential git curl xz-utils python3-venv
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
tools/setup.sh
make -j4 images
```

`make doctor` says what is missing, and `make help` lists the targets. After changing
the SDK, the compiler or `PASS_TIMING`, build into a fresh `OUT`.

| Command | Result |
| --- | --- |
| `make main` | `out/main/main.bin` |
| `make -j4 both` | `out/controller/F5-RF-dev.bin` and `out/dongle/F5-Dongle-dev.bin` |
| `make -j4 dist` | The files of a release in `out/dist` |

## Windows

This builds the two Telink images; for Main use WSL. Install
[Git for Windows](https://git-scm.com/download/win) first, whose shell the Makefile
uses. Then, in PowerShell:

```powershell
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
.\tools\setup.ps1
.\make.ps1 -j4 both
```

`setup.ps1` also installs LLVM-MinGW for GNU Make, the host compiler and clang-tidy;
`-NoHostTools` skips it. Where the documentation says `make`, use `.\make.ps1`.

## Settings

Put settings of your machine into `local.mk` next to the Makefile, which git ignores.
To use tools installed elsewhere:

```make
F5_TOOLS := ../my-tools
```

`F5_TOOLS` in the environment also tells a setup script where to install. The other
variables are at the top of the [Makefile](../Makefile).

## Python for the tests

`make venv` creates `work/venv` with the test packages and the pinned clang-format. It
needs Python 3.10 or later.

## Editors

`make compile-commands` writes `compile_commands.json` for the Telink sources. It
describes TC32 as Thumb code, so findings about code generation do not apply.
`TARGET=dongle` shows the sources in `common/` as the receiver sees them.

## Releases

Try the images on the hardware first and write the run into the
[log](hardware-checklist.md#log): CI only runs the emulator. Then push a tag that
starts with `v`:

```sh
git tag -s v1.0.0 -m "v1.0.0"
git push origin v1.0.0
```

[release.yml](../.github/workflows/release.yml) tests that commit and publishes
`out/dist`. A tag with a hyphen, such as `v1.1.0-rc.1`, becomes a pre-release, which
the download links in the README skip.
