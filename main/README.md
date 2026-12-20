# Vader 5 Pro main MCU

Firmware for the MH2113 main processor, developed from a reconstruction of the
factory image 7.2.2.8. The tag `main-reconstruction-v1` builds that 218,504-byte
image byte for byte. Later commits no longer match it. They have been flashed
to one Vader 5 Pro through its USB loader and run there; what was tried on that
controller is everyday use, not every code path.

On Linux x86-64 or WSL, install GNU Make, curl, tar, sha256sum and a C
compiler for the machine itself. Run from `main/`.

```sh
sh tools/setup.sh
export PATH="$PWD/../../gcc12/bin:$PATH"
make -j4 verify
make check
```

`verify` checks what the boot code and a later update need from the image: its
size, the vector table, the SRAM bounds, and the update slots and report
handlers of the USB loader. `check` runs two kinds of tests.

The native tests in [tests/native](tests/native) build the code that touches no
hardware for the machine that runs make, and run it there with the address and
undefined-behaviour sanitizers. `make native` runs them alone. A test links the
firmware sources it names in the Makefile and defines what those need from
other modules, so it can only cover a module that calls nothing outside
itself; today that is all of `input/`, which needs one driver header for the
types of a raw sample, all of `lighting/` and all of `haptics/`. Pass `HOSTCC=` to name the
compiler and `HOSTFLAGS=` to build without the sanitizers.

The emulator tests run the built image's functions in unicorn and need Python
3.10+ and `unicorn==2.1.4`. They find code and data by ELF symbol, and struct
fields by the offsets that `tests/layout.c` lists from the headers.
`make lint` runs GCC's static analyzer and clang-tidy with the project's
checks; pass `CLANG_TIDY=` to name another binary. The project's sources build
with `-Wall -Wextra -Werror`.
Override `PYTHON`, `CROSS`, `HOSTCC`, `ST_DIR` or `EF_DIR` as needed.
It starts with [tools/layers.py](tools/layers.py), which checks that the
directories include each other only downwards: board, core, services, app.
[tools/layers.allow](tools/layers.allow) lists the includes that still break
that rule; the list may only shrink.

Setup installs Arm GCC 12.3.1, STM32F10x StdPeriph 3.5.0 and EasyFlash next to
the checkout. Existing directories are reused. [OpenFlydigi](https://github.com/mkaliaha/openflydigi/blob/main/docs/research/vader5.md)
provided the image URL, initial entry points and independent GPA6 protocol checks.
