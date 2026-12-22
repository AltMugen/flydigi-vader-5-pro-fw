# Vader 5 Pro main MCU

Firmware for the MH2113 main processor, developed from a reconstruction of the
factory image 7.2.2.8. The tag `main-reconstruction-v1` still builds that image
byte for byte; later commits do not match it.

| Topic | Where |
| --- | --- |
| Modules, the path of a sample, states, shared state, memory | [Architecture](../docs/architecture.md#main) |
| The tests, and how to compare with the factory image | [Testing](../docs/testing.md#the-main-mcu) |
| What to try on a controller, and the measured times | [Hardware checklist](../docs/hardware-checklist.md) |

## Build

The [quick start](../README.md#build) sets up all three images. For this one
alone, on Linux x86-64 or WSL with GNU Make, curl and a host C compiler, run
from the top of the repository:

```sh
sh main/tools/setup.sh
make venv
make main         # out/main/main.bin
make check-main
make lint-main
```

Setup installs Arm GCC 12.3.1, STM32F10x StdPeriph 3.5.0 and EasyFlash into
`work/toolchain`. `make` inside `main/` works too and builds into `main/out`;
there the targets are `verify`, `check`, `native`, `diff` and `lint`. Override
`PYTHON`, `CROSS`, `HOSTCC`, `CLANG_TIDY`, `ST_DIR` or `EF_DIR` as needed.

## Layers

A directory includes its own layer and those below it, with the limits given
under the table.

| Layer | Directories | What it holds |
|---|---|---|
| base | `base` | types and interfaces every layer shares, no code |
| board | `startup` `driver` | registers, pins, clocks |
| core | `input` `mapping` `haptics` `lighting` | arithmetic over plain data |
| services | `storage` `usb` | flash records by key, the update loader |
| app | `profile` `display` `system` `protocol` `control` | everything that joins them: records, the display board, settings and status, commands, the scheduler |

- **base** includes none of the others.
- **A core directory** includes only itself and base, not another core
  directory. What it needs from outside it declares itself or finds in base, and
  the layer above provides it. This is what lets the native tests build it alone.
- **A service** includes itself, base and the board, not the other service.
- **The app layer** includes everything below and is the only place where
  modules meet. In it, `system` is the state that everyone reads and asks, and
  `control` acts on it. Only `control` includes `control`, and it includes
  everything. `display` and `protocol` include `system`, which includes neither.
  The headers of `profile`, `system` and `control` include nothing of `display`
  or `protocol`.
- **To call upwards**, a header declares a function as provided by the app, and
  a file of `control` defines it, such as
  [settings_port.c](control/settings_port.c).

`make lint` checks this by the `#include` lines, with
[check-layers.py](tools/check-layers.py). The includes between app directories
that the rules do not settle are listed there. That list only gets shorter.

## Conventions

New and reworked code follows these.

1. **One `.c`, one `.h` of the same name.** A header declares only what its
   `.c` defines, apart from functions "provided by the app", see above.
2. **Includes carry the directory**, `#include "driver/adc.h"`, inside the
   file's own directory too. The order is the file's own header, the project,
   libraries, libc.
3. **Names.** A module's functions are `module_verb`: `transfer_start`,
   `dock_update`. A request that is carried out later is `request_*`. A
   predicate returns `bool` and reads as a statement. A file is named with a
   noun for what it holds, and new files do not repeat a name of another
   directory.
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
   `CAL_TIMEOUT_MS`, `GAIN_UNITY`. A frame or a record is read through a
   packed struct with a `_Static_assert`, or with `get_le16` and `put_le16`
   from `base/bytes.h`, not as `data[7]`.
8. **Functions.** One task each, about 40 lines and three levels of nesting at
   most. A flag parameter becomes two functions or an enumeration. Left and
   right, or X and Y, are an array and a loop over `Side` from `base/side.h`.
9. **No traces of the reconstruction.** A wrapper around one expression is
   inlined, and an empty stub or a field that is only written is removed.
10. **Comments.** Every piece of state says what it means and who changes it.
    Every formula says where its coefficients come from.

Known exceptions, which need no fixing on their own:

- [transport.c](protocol/transport.c) keeps its queues and
  [reports.c](usb/reports.c) its buffer beside the struct (6).
- About ten functions are longer than 40 lines, mostly flat `switch` statements
  and lists of register writes (8).
- A few things have no effect but can be reached by a host, and their comments
  say so: event operations of [injection.c](protocol/injection.c) and the
  diagnostic groups 8 and 9 of
  [diagnostic_commands.c](protocol/diagnostic_commands.c) (9).
- Nothing sets `DEVICE_RESUMING`, `STATE_READY`, `SEQ_EXIT` and
  `SEQUENCE_KEEPS_COMPANION` (9).
- `PIN_USB_ROUTE`, `PIN_POWER_MODE_*`, `PIN_STANDBY_*`, `RADIO_POWER_*` and
  `SERVICE_POWER_OFF` are guesses, see the
  [protocol notes](../docs/protocol.md#not-understood-yet) (3).

[OpenFlydigi](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the image URL, initial entry points and independent GPA6 protocol
checks.
