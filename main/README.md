# Vader 5 Pro main MCU

Firmware for the MH2113 main processor, developed from a reconstruction of the
factory image 7.2.2.8. The tag `main-reconstruction-v1` still builds that image
byte for byte; later commits do not match it. See
[Architecture](../docs/architecture.md#main) for how it works and
[Testing](../docs/testing.md#the-main-mcu) for the tests.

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

`make` inside `main/` works too and builds into `main/out`.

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

On top of the [rules for all three images](../CONTRIBUTING.md#code):

- **One `.c`, one `.h` of the same name.** Includes carry the directory,
  `#include "driver/adc.h"`, inside the file's own directory too. The order is the
  file's own header, the project, libraries, libc.
- **Names.** Functions are `module_verb`. A request that is carried out later is
  `request_*`.
- **Types.** Signatures and RAM structs use the enumeration's name. A field of a wire
  or flash struct stays `uint8_t`, with a comment that names the enumeration.
- **Return codes** are `bool` or a named status whose `..._OK` is 0.
- **State.** A module's variables sit in one `static struct`, with an `*_init()` that a
  test can call again. No `extern` variables other than `const` tables.
- **Numbers.** A constant carries its unit, as `HOLD_MS` does. Frames and records are
  read through a packed struct with a `_Static_assert`, not as `data[7]`.
- **Sides.** Left and right are an array and a loop over `Side` from `base/side.h`.
- **Comments** say what a piece of state means and who changes it, and where the
  coefficients of a formula come from.

[OpenFlydigi](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the image URL, initial entry points and independent GPA6 protocol
checks.
