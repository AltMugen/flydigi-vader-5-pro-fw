# Differential tests

These run the same inputs through this image and the factory one and compare what
crosses a boundary whose format has not changed: request and reply frames, the radio
chip's commands, flash records, profiles, USB packets. RAM structs are not compared,
as their layout differs. A function whose signature changed is compared through its
caller. The docstring of each suite says what it sends and what it leaves out, and
[harness.py](harness.py) documents what the suites share.

## Running

`make diff-main` at the top of the repository builds the factory image's ELF into
`work/` when it is missing, with
[tools/reference.sh](../../../tools/reference.sh), and runs every suite. With an ELF
that is already built, or for one suite, from `main/`:

```sh
make diff REF_ELF=/path/to/reference.elf
PYTHONPATH=tests:tests/diff python3 -B tests/diff/test_diff_smoke.py out/main.elf "$REF_ELF"
```

The reference is what the tag `main-reconstruction-v1` builds. Extract that tag on
Linux: it has a file `aux.c`, a reserved name on Windows.

| Variable | Default | What it does |
|---|---|---|
| `DIFF_RUNS` | 200 | random inputs a generator adds to its fixed ones |
| `DIFF_SEED` | 7228 | seed of the random inputs |
| `DIFF_SHOW` | 20 | divergences printed before the test fails |
| `DIFF_PART` | 1/1 | `i/n`: run the i-th of n parts. Splits `Commands`, `Pass` and `Profiles`; the others run whole in every part |

## Reading a divergence

```
DIVERGENCE dispatch:5aa5040200000000000000000000000000000000000000000000000000000006
  reference (32 5aa504010000000000000000000000000000000000000000000000000000000521)
  image     (0 212121212121212121212121212121212121212121212121212121212121212121)
```

The first line is the case: what was called and its input. The next two are what each
image gave back, bytes in hex and numbers in decimal. `fault(...)` means the emulator
stopped the call.

It is either a regression, which is fixed in the code, or a change on purpose, which
is recorded in the commit that makes it. The test is not changed to fit.

## divergences.md

An entry for one case copies the three lines above:

```
### DV-<n>: <what differs, in a few words>

- Case: `<the case after DIVERGENCE>`
- Reference: `<the reference line>`
- Image: `<the image line>`
- Commit: `<short hash of the commit that changes the behaviour>`
- Why: <what was wrong in the factory image, and why the new answer is right>
```

An entry for a family of cases has `Cases` in place of `Case`. Its three lines are
Python regular expressions that the whole text must match, and `{name}` in an answer
stands for what the group `(?P<name>...)` of `Cases` matched:

```
- Cases: `radio:(?P<command>0[04]):(?P<data>(..){0,3})`
- Reference: `\(1 {command}[0-9a-f]*\)`
- Image: `\(0 {command}\)`
```

Write the rule as narrow as the change, since it also accepts cases that no test sends
yet, and start it with the word that begins the cases of its suite. An entry for a
single case wins over a family. An entry that no case matches any more is not
reported: remove it when its change is undone.

## Adding a suite

Write `test_diff_<suite>.py`; `make diff` picks it up. Start every case string with a
word of its own, followed by the whole input. Draw random inputs from `generator()`
and size them with `runs()`. Stub hardware and the far side of a boundary, never a
function whose RAM state you would then have to fake. A function that the factory
image has under another name goes into [symbols.py](symbols.py).
