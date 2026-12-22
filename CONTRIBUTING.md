# Contributing

## Before a commit

```sh
make venv   # once: the test packages and clang-format
make format
make -j4 check-all
make lint-both lint-main
make diff-main   # when main/ changes
```

All must pass. [Testing](docs/testing.md) says what they cover. A change
to interrupt code, the radio, USB, power or the update also needs a run on
hardware, because the emulator cannot see timing.

## Code

These rules hold everywhere, and `main/` has
[more of its own](main/README.md#conventions).

- **Names instead of numbers.** Registers, pins, timing constants and command
  bytes have names. A number whose meaning is unknown gets a comment that says
  so, and a line under "Not understood yet" in the
  [protocol notes](docs/protocol.md).
- **Layouts are asserted.** A struct that crosses a wire or sits in flash
  carries a `STATIC_ASSERT` on its size and offsets.
- **State has an owner.** A variable is defined in one module and declared in
  that module's header.
- **Shared state is taken with interrupts off.** See
  [architecture](docs/architecture.md#interrupts-and-shared-state).
- **RAM functions of the Telink images are not `static`**, and interrupt code
  does not gain new calls into flash. See [architecture](docs/architecture.md#code-in-ram-of-the-telink-images).
- **Nothing unused.** Code and state that nothing reads are removed, not
  kept for later.
- **Comments say why.** What the code does should be clear from its names.
- **Warnings are errors** in this project's sources. Turning a clang-tidy
  check off needs its reason in [.clang-tidy](.clang-tidy).

Formatting is whatever `make format` produces.

## Commits

One change per commit. The subject is a sentence in the imperative that says
what changes, without a prefix or a trailing period:

```
Keep a report for the next pass when the receiver's endpoint is busy
```

The body says what was wrong and why the change is right, in plain sentences.
It names what was tried on hardware and what was not.

A change in behaviour comes with a test, or with a reason why the emulator
cannot test it.

## Documentation

A change that alters a frame, a command or the update goes into the
[protocol notes](docs/protocol.md) in the same commit. The same holds for the
[architecture](docs/architecture.md) when a module, a path or the memory
layout changes.
