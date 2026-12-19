# Flydigi Vader 5 Pro firmware

The [main controller firmware](main/) reproduces the 7.2.2.8 factory image
byte for byte. See its [build and verification instructions](main/README.md).

The rest of this page covers the two Telink B80 targets, the controller
radio and the USB receiver.

| Target | Based on | Build | Output |
| --- | --- | --- | --- |
| [Controller radio](controller/) | 1.0.4.8 | `make controller` | `out/controller/F5-RF-dev.bin` |
| [USB receiver](dongle/) | 0.4.8.5 | `make dongle` | `out/dongle/F5-Dongle-dev.bin` |

Both images still report the factory version numbers.

The [reconstruction-v1 tag](https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw/tree/reconstruction-v1)
reproduces the factory images byte for byte and includes the factory comparison
and Ghidra tools. `master` starts from that code and no longer matches them.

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

Both images run on one controller and one receiver: input, rumble, the radio
link, power from battery and repeated updates over USB. Nothing else has been
tested, and power consumption has not been measured.

**Flashing is at your own risk.** The only way to install or replace an image
is the update over USB that the image itself provides, and an image that
starts but cannot run that update can only be replaced with a Telink
programmer. Read [flashing](docs/flashing.md) first.

## Quick start

On Linux x86-64, in a path without spaces:

```sh
sudo apt install build-essential git curl xz-utils
git clone https://github.com/savely-krasovsky/flydigi-vader-5-pro-fw.git
cd flydigi-vader-5-pro-fw
tools/setup.sh
make -j4 both
```

`tools/setup.sh` downloads the pinned Telink SDK and compiler into
`work/toolchain`. On Windows run `.\tools\setup.ps1` and then
`.\make.ps1 -j4 both`. The build needs no Python, hardware or factory files.

To run the tests:

```sh
make venv
make -j4 check-both
```

`make help` lists every target, and `make doctor` says what is missing.

## Documentation

| Document | Contents |
| --- | --- |
| [Building](docs/building.md) | Setup on Linux and Windows, build settings, editors |
| [Flashing](docs/flashing.md) | What an update does, what the device checks, recovery |
| [Architecture](docs/architecture.md) | Source tree, main loops, report paths, memory and flash layout |
| [Testing](docs/testing.md) | The emulator tests, how to add one, what they cannot cover |
| [Protocol](docs/protocol.md) | Frames, commands, radio packets, USB endpoints, the update |
| [Contributing](CONTRIBUTING.md) | Checks before a commit, code and commit conventions |

## License

[Apache License 2.0](LICENSE). This project is unofficial and not affiliated
with Flydigi or Telink. The sources began as a reconstruction of the factory
firmware, and the license covers this project's own contributions only; see
[NOTICE](NOTICE).
