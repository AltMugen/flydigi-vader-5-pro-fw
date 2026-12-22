# Vader 5 Pro main MCU

Firmware for the MH2113 main processor, developed from a reconstruction of the
factory image 7.2.2.8. The tag `main-reconstruction-v1` builds that 218,504-byte
image byte for byte. Later commits no longer match it. They have been flashed
to one Vader 5 Pro through its USB loader and run there; what was tried on that
controller is everyday use, not every code path.

The [quick start](../README.md#build) sets up all three images. For this one
alone, on Linux x86-64 or WSL with GNU Make, curl and a C compiler for the
machine itself, run from the top of the repository:

```sh
sh main/tools/setup.sh
make venv
make main
make check-main
```

The image is `out/main/main.bin`. `make` inside `main/` works too and builds
into `main/out`. `make check-main` runs `verify` and `check` of this directory's
[Makefile](Makefile).

`verify` checks what the boot code and a later update need from the image: its
size, the vector table, the SRAM bounds, and the update slots and report
handlers of the USB loader. `check` runs two kinds of tests.

The native tests in [tests/native](tests/native) build the code that touches no
hardware for the machine that runs make, and run it there with the address and
undefined-behaviour sanitizers. `make native` in `main/` runs them alone. A
test links the firmware sources it names in the Makefile and defines what those
need from other modules, which suits code that works on what it is given. The
tests link `input/`, `mapping/`, `haptics/` and `lighting/`, and these parts of
the app:

- `profile/`: the defaults, the upgrade of old profiles and the live copies of
  the mapping and the lighting;
- `protocol/`: the upload of a profile, the packet queue, the input reports, the
  commands of the radio chip and the injections a host can make;
- `system/`: the choice of connection mode, the queue of changes and the time
  of a pass;
- `control/`: the choice of state and the sleep policy;
- `display/`: the icons and what the indication shows.

The USB loader in `usb/` is tested there as well: `test_usb_image.c` has the
bounds of the image slots and the writes to them, and `test_usb_requests.c` the
control transfers and the update reports, broken off and out of order too. Its
registers and its flash are plain memory at their own addresses, which needs
Linux on x86-64. Two defects that remain are tests marked `expected_failure`: a
data packet shorter than announced counts as a whole one, and an answer carries
the ID of the last report the host sent. Such a test has to fail; once it
passes, `make native` asks for the mark to go.

Pass `HOSTCC=` to name the compiler and `HOSTFLAGS=` to build without the
sanitizers.

The emulator tests run the built image's functions in unicorn and need Python
3.10+ and `unicorn==2.1.4`. They find code and data by ELF symbol, and struct
fields by the offsets that `tests/layout.c` lists from the headers.
[test_preemption.py](tests/test_preemption.py) interrupts the main loop's side
of the exchanges with an interrupt at each instruction: the frames of the radio
chip and the dock, the queues, the tick, and the writes to flash that a USB
update can come into. It checks that nothing is torn, lost or counted twice.
`PREEMPT_FULL=1` tries every pair of points for two interrupts and takes two to
three minutes. [Architecture](../docs/architecture.md#interrupts-and-shared-state)
lists the shared state.

`make lint-main`, or `make lint` in `main/`, checks the [layers](#layers) and
then runs GCC's static analyzer and clang-tidy with the project's checks; pass
`CLANG_TIDY=` to name another binary.
The project's sources build with `-Wall -Wextra -Werror`. Override `PYTHON`,
`CROSS`, `HOSTCC`, `ST_DIR` or `EF_DIR` as needed.

`make PASS_TIMING=1` builds an image, not for release, that times each pass of
the main loop and the steps it consists of.
[tools/pass_timing.py](tools/pass_timing.py) reads the mean and the worst case
of both for each state from the controller; see
[pass_timing.h](system/pass_timing.h). The
[hardware checklist](../docs/hardware-checklist.md#time-of-a-pass) says how to
measure and has the results.

[Architecture](../docs/architecture.md#main) describes the modules, the path of
a sample and the states.

## Differential tests

The emulator tests compare the image with expectations written in Python,
which changed along with the code. The differential tests in
[tests/diff](tests/diff) compare it with the factory image instead: they run
the same inputs through both in unicorn and compare what crosses a boundary
whose format has not changed, such as request and reply frames, the radio
chip's commands, flash records and profile blobs. They are meant for what is
hard to try by hand: broken and edge-case frames, rare commands, the limits of
profiles and calibration.

They need the ELF of the factory image, built from the tag
`main-reconstruction-v1`; [tests/diff/README.md](tests/diff/README.md) says
how to build it. Then, in this directory:

```sh
make diff REF_ELF=/path/to/reference.elf
```

`DIFF_RUNS=2000` adds random inputs. `DIFF_PART=1/3`, `2/3` and `3/3` split the
long suites between three processes.

`make check` does not run them. A case where this image answers differently on
purpose, because the factory image was wrong there, is recorded in
[divergences.md](tests/diff/divergences.md) with the commit that changed it and
the reason. Any other difference fails the test, and is fixed in the code, not
in the test. [tests/diff/README.md](tests/diff/README.md) lists the suites,
explains the output and the entries, and says how to add a suite.

## Layers

A directory includes its own layer and those below it, with the limits given
under the table.

| Layer | Directories | What it holds |
|---|---|---|
| base | `base` | types and interfaces every layer shares, no code |
| board | `startup` `driver` | registers, pins, clocks |
| core | `input` `mapping` `haptics` `lighting` | arithmetic over plain data |
| services | `storage` `usb` | flash records by key, the update loader |
| app | `profile` `display` `system` `protocol` `control` | what the records hold and their live copies, the display board and what it shows, the settings and the status, commands, the scheduler and the state machines |

Anything may include base, and base includes none of the others. A board file
may include board files. A core directory includes nothing but itself and base,
not even another core directory: it works on what it is given and returns what
it found. What it needs from the board or the app it declares itself or finds
in base, and that layer provides it; this is what lets tests/native build it
for the build machine, and such a test stops linking when its module reaches
for a neighbour. A service includes itself and the board, not the other
service. The app layer includes every layer below and is the only place where
modules meet.

Within the app layer, `system` is the state that everyone reads and asks: the
settings and the records in use, the device status, the queues, the selected
stage and the requests for a restart. `control` carries that out: the start,
the scheduler, the change of states, power and sleep. Only `control` includes
`control`, and it includes everything. `display` and `protocol` include
`system`, which includes nothing of them. What `system` or `protocol` has to
tell, it calls through a function that its header declares as provided by the
app, and a file of `control` defines it, such as
[settings_port.c](control/settings_port.c). The headers of `profile`, `system`
and `control` include nothing of `display` or `protocol`.

`make lint` checks all of this by the `#include` lines, with
[check-layers.py](tools/check-layers.py), whose own test runs with it. It also
lists the pairs of a `.c` file and an app directory that the rules leave open,
between `display` and `protocol`, between `profile` and `system`, and from
`display` and `protocol` to `profile`. That list only gets shorter: a new pair
fails the check, and so does an entry whose include is gone.

## Conventions

New and reworked code follows these. Every module has been brought to them
once. What is known to remain:

- A few modules keep their state in several statics instead of one struct:
  [transport.c](protocol/transport.c), [keyboard.c](protocol/keyboard.c),
  [tilt.c](mapping/tilt.c) and [reports.c](usb/reports.c) (6).
- A short request or a lone byte has no struct: `data[0]` stands on the line
  that gives it a name (7).
- About ten functions are longer than 40 lines, among them flat `switch`
  statements and lists of register writes, which parts would not make
  clearer (8).
- Some base names are used in two directories, such as `device` in `system/`
  and `usb/` (3).
- Two things that do nothing are still there because a host can send them, under
  a comment that says "kept from the factory image" (9): the event operations
  of [injection.c](protocol/injection.c), which only check their range, and the
  diagnostic groups 8 and 9 of
  [diagnostic_commands.c](protocol/diagnostic_commands.c), which answer zeros.
- A few values that nothing sets still have code (9): `DEVICE_RESUMING` and with
  it `STATE_READY`, see [modes.h](system/modes.h), and `SEQ_EXIT` and
  `SEQUENCE_KEEPS_COMPANION`, see
  [service_sequence.h](control/service_sequence.h).
- Some names are guesses, and their comments say so (3): the pins `PIN_USB_ROUTE`,
  `PIN_POWER_MODE_*` and `PIN_STANDBY_*`, the levels `RADIO_POWER_*`, and
  `SERVICE_POWER_OFF`, which is probably an update of the display board. The
  [protocol notes](../docs/protocol.md#not-understood-yet) list what is not
  understood, and the
  [hardware checklist](../docs/hardware-checklist.md#open-questions) what would
  settle it.
- 24 functions run from SRAM (`RAM_CODE`, [ram_code.h](base/ram_code.h)). With
  them the worst pass measured on the cable and over the receiver takes 945 to
  965 us of its 1 ms, so the set stays. An image without them has not been
  measured on a controller, so what they save is not known.
- Where this firmware answers differently from the factory image on purpose,
  [divergences.md](tests/diff/divergences.md) says what and why.

Two defects are known and not fixed. The first was seen in the emulator, the
second follows from the code, and neither has been tried on a controller:

- The profile cache accepts some mappings that the engine then refuses, such as
  one with six bindings on a button of its second layer. The engine goes on with the
  mapping it had, but its layers are read from the cache, which holds the new
  record by then. If the player changes the layer while a macro holds a key,
  the change fails halfway and the key stays pressed
  ([cache.c](profile/cache.c), [layers.c](mapping/layers.c)).
- If no sector of the settings area in flash is valid, EasyFlash formats the
  area and asks for a default setting. [port.c](storage/port.c) gives it none,
  as the factory image does, and it stops in an endless loop before the
  watchdog runs, so the controller hangs until its power is cut.

These are the conventions:

1. **One `.c`, one `.h` of the same name.** A header declares only what its
   `.c` defines. The exception is a port: a header declares functions that
   a layer above provides, or in the app layer `control`, under a comment
   that says "provided by the app".
2. **Includes carry the directory**, `#include "driver/adc.h"`, inside the
   file's own directory too. The order is the file's own header, the project,
   libraries, libc.
3. **Names.** A module's functions are `module_verb`: `transfer_start`,
   `dock_update`. A request that is carried out later is `request_*`. A
   predicate returns `bool` and reads as a statement. A file is named with a
   noun for what it holds, and no two directories share a base name.
4. **Types.** A truth value is `bool`. An enumeration is
   `typedef enum { ... } Name;`, and signatures and the fields of RAM structs
   use that name. A field of a wire or flash struct stays `uint8_t`, with a
   comment that names the enumeration it holds.
5. **Return codes.** A function returns `bool` for done or not done, or a
   named status enumeration whose `..._OK` is 0. No bare `-3`, `2` or `0xfe`.
6. **State.** A module's file-scope variables sit in one `static struct`.
   Headers have no `extern` variables other than `const` tables. A getter
   returns a pointer to `const`, and changes go through a function. A module
   with state has an `*_init()` that a test can call again.
7. **Numbers.** A constant has a name that carries its unit:
   `CENTER_WINDOW_MS`, `GAIN_UNITY`. A fixed-point scale has a name. A frame or
   a record is read through a packed struct with a `_Static_assert`, or with
   `get_le16` and `put_le16` from `base/bytes.h`, not as `data[7]`.
8. **Functions.** One task each, about 40 lines and three levels of nesting at
   most. A flag parameter becomes two functions or an enumeration. Left and
   right, or X and Y, are an array and a loop over `Side` from `base/side.h`.
9. **No traces of the reconstruction.** A wrapper around one expression is
   inlined, and an empty stub or a field that is only written is removed.
10. **Comments.** Every piece of state says what it means and who changes it.
    Every formula says where its coefficients come from. What the code does is
    clear from its names.

Setup installs Arm GCC 12.3.1, STM32F10x StdPeriph 3.5.0 and EasyFlash into
`work/toolchain`. Copies next to the checkout, where it used to put them, are
still found. [OpenFlydigi](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the image URL, initial entry points and independent GPA6 protocol checks.
