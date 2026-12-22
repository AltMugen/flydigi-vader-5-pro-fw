# Testing

Most tests run functions of the linked images in
[Unicorn](https://www.unicorn-engine.org/) on the host. They need no device and no
factory files. `make venv` installs the packages, and `make help` lists the targets.

| Command | Checks |
| --- | --- |
| `make -j4 check-all` | All three images |
| `make check-main` | The main MCU |
| `make -j4 check-both` | Both Telink images, and the link between them |
| `make test T=update TARGET=dongle` | One test file on one Telink image |
| `make diff-main` | The main MCU [against the factory image](#against-the-factory-image) |
| `make lint-both lint-main` | clang-tidy; for `main/` also the [layers](../main/README.md#layers) and GCC's analyzer |
| `make format-check` | Formatting |

GitHub Actions runs all of these for every pull request.

## The Telink images

TC32 is Telink's own instruction set, close to Thumb-1.
[tests/tc32.py](../tests/tc32.py) translates a routine to Thumb-1 and runs it with
the image's RAM and the peripheral registers as plain memory. Calls that would reach
a peripheral are intercepted and recorded or answered by the test.

The first lines of each file in [tests/](../tests) say what it covers. A new test has
to go into the list in [tests/check.py](../tests/check.py), or `check-both` does not
run it.

## The main MCU

- **`verify`** checks what the boot code and an update need from the image.
- **Emulator tests**, `main/tests/test_*.py`, find code and data by symbol and struct
  fields by the offsets that [layout.c](../main/tests/layout.c) lists.
- **Native tests**, `main/tests/native/test_*.c`, build code that touches no hardware
  for the host, with the address and undefined-behaviour sanitizers. The
  [Makefile](../main/Makefile) names the sources each one links. The two of the USB
  loader need Linux on x86-64.

A native test marked `expected_failure` stands for a known defect and has to fail.
There are two, both in the USB loader: a data packet shorter than announced counts as
a whole one, and an answer carries the ID of the last report the host sent.

[test_preemption.py](../main/tests/test_preemption.py) runs an interrupt handler
before every instruction of the code that shares
[state](architecture.md#interrupts-and-shared-state) with it. `PREEMPT_FULL=1` tries
every pair of places for two interrupts, in two to three minutes.

### Against the factory image

`make diff-main` runs the same inputs through this image and the factory one, 7.2.2.8,
and compares frames, flash records and profiles. It builds the factory image from the
tag `main-reconstruction-v1` when it is missing. `check-main` does not include it.

A difference on purpose is recorded in
[divergences.md](../main/tests/diff/divergences.md). Any other is a bug in the code,
not in the test. See [its README](../main/tests/diff/README.md).

## What the tests do not cover

- Interrupt timing, and how long any code takes. The main MCU's loop is measured
  [on the controller](hardware-checklist.md#time-of-a-pass).
- Range, interference and channel changes on the air.
- USB as a real host sees it, including enumeration.
- Recovery from a failed update.
- Power consumption and stack usage.

A change that can affect these needs a controller and a receiver: at least input,
rumble, the radio link, running from the battery and repeated updates over USB. The
[hardware checklist](hardware-checklist.md) has the full list and the
[log](hardware-checklist.md#log).
