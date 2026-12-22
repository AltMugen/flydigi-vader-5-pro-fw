# Testing

The tests run the linked images in an emulator on the host, and some of the main
MCU's code built for the host itself. They need no controller, no receiver and
no factory files.

The tests of the two Telink images are in `tests/`, and most of this page is
about them. The main MCU's are in `main/tests/`, see
[below](#the-main-mcu).

## What to run

| Command | Checks | Needs |
| --- | --- | --- |
| `make -j4 check-all` | What `check-both` and `check-main` do | Python with the test packages |
| `make check-main` | The main MCU's image, and its code that touches no hardware built for the host | The same |
| `make diff-main` | The main MCU's image against the factory one, [see below](#against-the-factory-image) | The same, Linux x86-64 and the tag `main-reconstruction-v1` |
| `make verify` | Headers, CRCs, memory layout and DMA buffers of both Telink images | Python |
| `make -j4 check-both` | Every test on both Telink images, then the two images against each other | Python with the test packages |
| `make check-controller`, `make check-dongle` | Every test on one image | The same |
| `make test T=update TARGET=dongle` | One test file on one image | The same |
| `make lint-both` | clang-tidy with the checks in [.clang-tidy](../.clang-tidy) | clang-tidy |
| `make lint-main` | The [layers](../main/README.md#layers) of `main/`, then GCC's static analyzer and clang-tidy on it | clang-tidy |
| `make format-check` | That clang-format would change nothing | `make venv` |

`make venv` installs the test packages, see
[building](building.md#python-for-the-tests). Run `make -j4 check-all`,
`make lint-both lint-main` and `make format-check` before a commit, and
`make diff-main` when `main/` changes. GitHub Actions runs all of these for
every pull request.

## How the tests work

TC32 is Telink's own instruction set, close to Thumb-1.
[tests/tc32.py](../tests/tc32.py) translates the instructions of a routine to
Thumb-1 and runs them in
[Unicorn](https://www.unicorn-engine.org/), with the image's RAM at `0x840000`
and the peripheral registers at `0x800000` as plain memory.

A test picks a function by its symbol in the ELF file, prepares RAM and
registers, runs the function and inspects what it wrote. Calls that would
reach a peripheral, such as a flash write, a delay or the start of a radio
transmission, are intercepted at the call and recorded or answered by the
test. Everything else is the code that ships.

[tests/match.py](../tests/match.py) reads the ELF file, the linker map and the
image without external tools. It also holds the paths the tests share.

The tests use plain `assert`; there is no test framework. Each file runs on
its own and prints one line per group of cases.
[tests/check.py](../tests/check.py) runs them in order for one image.

## The tests

| File | Image | Subject |
| --- | --- | --- |
| [test_image.py](../tests/test_image.py) | both | Load image, update header, CRC, room above BSS, DMA buffers, SDK version |
| [test_ram_code.py](../tests/test_ram_code.py) | both | Which functions are in RAM, and which calls leave RAM from interrupt code |
| [test_routines.py](../tests/test_routines.py) | both | Small routines against an independent Python model |
| [test_settings.py](../tests/test_settings.py) | both | Loading the settings record and creating the device ID |
| [test_radio_setup.py](../tests/test_radio_setup.py) | both | Radio setup, including the SDK calls it links |
| [test_usb_setup.py](../tests/test_usb_setup.py) | both | Endpoint setup |
| [test_usb_commands.py](../tests/test_usb_commands.py) | both | Desktop reports on EP2, `E0` and `F3` requests on EP3 |
| [test_usb_out.py](../tests/test_usb_out.py) | both | USB OUT packets longer than the receive buffer |
| [test_queue_behavior.py](../tests/test_queue_behavior.py) | both | Queue limits, the EP4 retry and duplicate rules |
| [test_image_crc.py](../tests/test_image_crc.py) | both | The image CRC routine against zlib |
| [test_update.py](../tests/test_update.py) | both | The update into both slots on simulated flash, with transfer errors |
| [test_clean.py](../tests/test_clean.py) | both | A build from a bare copy of the sources produces the same image |
| [test_selector.py](../tests/test_selector.py) | controller | Choice between `EE` and `EF` reports |
| [test_tx.py](../tests/test_tx.py) | controller | Frame preparation interrupted at every instruction |
| [test_input_path.py](../tests/test_input_path.py) | controller | UART input to USB |
| [test_storage.py](../tests/test_storage.py) | controller | Records of the paired receiver |
| [test_cycle.py](../tests/test_cycle.py) | controller | One pass of the main loop |
| [test_dispatch.py](../tests/test_dispatch.py) | controller | Dispatch of reports from the main MCU and the host |
| [test_uart.py](../tests/test_uart.py) | controller | Reports to the main MCU leave one at a time |
| [test_receiver.py](../tests/test_receiver.py) | dongle | Receiver behaviour on synthetic radio frames and USB registers |
| [test_link.py](../tests/test_link.py) | both at once | Pairing, channel changes and input exchanged between the two images |

`test_link.py` needs both images built and runs with `TARGET=dongle`.
`check-both` takes care of that.

## Adding a test

1. Write `tests/test_<name>.py`. Take the image from `match.TARGET` and load
   it with the helpers in `tc32.py`; an existing test of the same module is
   the best starting point.
2. Run it with `make test T=<name> TARGET=<image>`.
3. Add it to the list in [tests/check.py](../tests/check.py), under the image
   it applies to. A test that is not in the list does not run in
   `check-both`.

Test the behaviour a caller can see. Addresses come from symbols, never from
constants in the test, so that a rebuild cannot make a test point at the wrong
place.

## The main MCU

`make check-main` runs `verify`, which checks what the boot code and an update
need from the image, and two kinds of tests:

- **Emulator tests**, `main/tests/test_*.py`. They run functions of the linked
  image in Unicorn, as above.
- **Native tests**, `main/tests/native/test_*.c`. They build code that touches no
  hardware for the host and run it with the address and undefined-behaviour
  sanitizers. The USB loader is among them, with its registers and flash as
  plain memory: [test_usb_image.c](../main/tests/native/test_usb_image.c) and
  [test_usb_requests.c](../main/tests/native/test_usb_requests.c). `make native`
  in `main/` runs these alone.

[test_preemption.py](../main/tests/test_preemption.py) is an emulator test of its
own kind. It stops a function of the main loop before every instruction, runs an
interrupt handler there and checks that nothing is torn, lost or counted twice.
It covers the exchanges in the table of
[shared state](architecture.md#interrupts-and-shared-state), and the writes of
the settings to flash that a USB update report comes into. The flash controller
there is a model after ST's manual, not the MH2113's. `PREEMPT_FULL=1` tries every
pair of places for two interrupts and takes two to three minutes; the other
tests do not need it.

`make lint-main` checks which directory of `main/` includes which, with
[check-layers.py](../main/tools/check-layers.py), before it runs the analyzers.

[Its README](../main/README.md) says which sources the native tests link and how
to name another compiler.

### Against the factory image

The main MCU's tests compare its image with expectations written in Python,
which have changed along with the code. `make diff-main` compares it with the
factory image 7.2.2.8 instead. It builds that image's ELF from the tag
`main-reconstruction-v1` into `work/` when it is missing. To use one that is
already built:

```sh
make -C main diff REF_ELF=/path/to/reference.elf
```

`REF_ELF` is the ELF that the tag `main-reconstruction-v1` builds, which is
the factory image byte for byte with the symbols of that tag.
[main/tests/diff/README.md](../main/tests/diff/README.md#the-reference-image)
says how to build it by hand. `check-main` and `check-all` do not run these
tests, since they need that ELF.

Each suite in `main/tests/diff/` loads both images into unicorn, sends the same
inputs to both and compares what crosses a boundary whose format has not
changed: request and reply frames, the radio chip's commands and frames,
flash records, profile blobs, and a few functions that take and give the same
thing in both, such as the stick pipeline. The inputs are edge values and
random ones from a fixed seed; `DIFF_RUNS` sets how many random ones.
`DIFF_PART=1/3`, `2/3` and `3/3` split the suites of the commands, the passes
and the profiles between three processes; the other suites run whole in each. A
case where this image answers differently on purpose is listed in
[divergences.md](../main/tests/diff/divergences.md) with the commit and the
reason, and any other difference fails.

They do not compare RAM structs, whose layout differs between the two images,
nor functions whose arguments changed form, except through their callers. What
a suite leaves out and why is in its docstring. Timing, interrupts and the
hardware are outside them, as they are for every test here.

## What the tests do not cover

The emulator has no clock and no peripherals. These are outside it:

- Interrupt timing, and how long any code takes. The preemption test above tries
  every place for an interrupt, not when one comes. An image built with
  `PASS_TIMING=1` measures the main MCU's loop
  [on the controller](hardware-checklist.md#time-of-a-pass).
- Radio behaviour: range, interference, channel changes on the air.
- USB as a real host sees it, including enumeration.
- Recovery from a failed update on hardware.
- Power consumption and stack usage.

## On hardware

A change that can affect any of the above needs a controller and a receiver.
The [README](../README.md#status) records what has been tried. With both Telink
images installed, the [hardware checklist](hardware-checklist.md) lists what to
try; the least is:

- Input.
- Rumble.
- The radio link.
- Running from the battery.
- Repeated updates over USB.

Say in the commit message what was tried on hardware and what was not.
