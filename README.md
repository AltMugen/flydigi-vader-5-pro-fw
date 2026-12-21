# Flydigi Vader 5 Pro firmware

[![CI](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/actions/workflows/ci.yml/badge.svg)](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/savely-krasovsky/flydigi-vader-5-pro-fw)](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest)

Open firmware for the three processors of the Flydigi Vader 5 Pro: the main
processor and the radio chip inside the controller, and the USB receiver. It
began as a reconstruction of the factory firmware and is now developed on its
own. The project is unofficial and not affiliated with Flydigi.

## Download

| Image | Processor | This firmware | Factory firmware it is based on |
| --- | --- | --- | --- |
| [Main](main/) | MH2113, Cortex-M3 | [F5-Main.bin](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest/download/F5-Main.bin) | [7.2.2.8](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_MH2113_Refactor_V7228_1130.bin) |
| [Controller radio](controller/) | Telink B80 | [F5-RF.bin](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest/download/F5-RF.bin) | [1.0.4.8](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) |
| [USB receiver](dongle/) | Telink B80 | [F5-Dongle.bin](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest/download/F5-Dongle.bin) | [0.4.8.5](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) |

The links to this firmware lead to the
[latest release](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/releases/latest),
the factory ones to Flydigi's own server. There is no release yet, so for now
the images have to be [built](#build).
[Flashing](docs/flashing.md#factory-images) lists the checksums of the factory
images. This firmware still reports the factory version numbers.

[flydigi-vader-5-pro-flasher](https://github.com/savely-krasovsky/flydigi-vader-5-pro-flasher)
writes either kind of image over USB.

**Flashing is at your own risk.** An image that starts but cannot run its own
USB update can only be replaced with a debug probe or a Telink programmer. Read
[Flashing](docs/flashing.md) first.

## Status

All three images have run on one controller and one receiver.

- **Main**: everyday use, not every code path. The last image tried on the
  controller is the one that `604f397` builds. Nothing after it has been tried,
  the [timing of the main loop](main/README.md) of a `PASS_TIMING=1` build
  included.
- **Controller radio and receiver**: input, rumble, the radio link, power from
  battery and repeated updates over USB.

Power consumption has not been measured. The
[hardware checklist](docs/hardware-checklist.md) says what to try on an image and
keeps the results.

## Build

On Linux x86-64 or WSL, in a path without spaces:

```sh
sudo apt install build-essential git curl xz-utils python3-venv
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
tools/setup.sh
make -j4 images
```

`tools/setup.sh` downloads the pinned compilers and libraries into
`work/toolchain`. The build needs no hardware and no factory files. To run the
tests:

```sh
make venv
make -j4 check-all
```

`make help` lists every target, and `make doctor` says what is missing. Windows
builds the two Telink images natively, see [Building](docs/building.md#windows).

## Changes from the factory firmware

Main:

- The USB loader checks the offsets and sizes the host sends, so an update
  cannot write outside its flash slot. It refuses a report under the ID of
  another and a chunk at an odd offset, and forgets a report that broke off.
- The code is split into [layers](main/README.md#layers), and its input,
  mapping, haptics and lighting arithmetic is tested without the hardware.
- It answers a few cases differently on purpose, such as a profile past the
  limits of a layer, which it refuses whole.
  [Divergences](main/tests/diff/divergences.md) lists them with the reasons.

Controller radio and receiver:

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

In all three, code and state that the factory images carry without using are
being removed, registers, pins and timing constants get names, and the build
uses `-Wall -Wextra -Werror` and clang-tidy.

Two tags keep the sources that reproduce the factory images byte for byte:
[reconstruction-v1](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/tree/reconstruction-v1)
for the two Telink images and
[main-reconstruction-v1](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/tree/main-reconstruction-v1)
for Main.

## Documentation

| Document | Contents |
| --- | --- |
| [Building](docs/building.md) | Setup on Linux and Windows, build settings, editors, releases |
| [Flashing](docs/flashing.md) | Factory images, what an update does, what the device checks, recovery |
| [Architecture](docs/architecture.md) | Source tree, main loops, report paths, memory and flash layout |
| [Main MCU](main/README.md) | Layers and code conventions of `main/`, its build and tests |
| [Testing](docs/testing.md) | The emulator tests, how to add one, what they cannot cover |
| [Hardware checklist](docs/hardware-checklist.md) | What to try by hand on a controller for each checkpoint image, and the log of the runs |
| [Protocol](docs/protocol.md) | Frames, commands, radio packets, USB endpoints, the updates |
| [Contributing](CONTRIBUTING.md) | Checks before a commit, code and commit conventions |

## License

[Apache License 2.0](LICENSE). It covers this project's own contributions only
and grants no rights in the factory firmware. [NOTICE](NOTICE) says so in full
and lists the libraries the images contain.
