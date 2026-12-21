# Differential tests

The tests in this directory run the same inputs through this image and through
the factory one, and compare what comes out. The other tests compare the image
with expectations written in Python, which have changed along with the code;
these compare it with the image that shipped.

Only what crosses a boundary whose format has not changed is compared: request
and reply frames, what goes to flash, profile blobs. RAM structs are not
compared, because their layout differs between the two images. A function
whose arguments or result changed form is not a boundary either, even if it
kept its name: the factory `parse_request()` returns 0 or -1, this one `true`
or `false`. Such a function is compared through its caller.

## The reference image

The reference is the ELF of the tag `main-reconstruction-v1`, which builds the
factory image 7.2.2.8 byte for byte and carries the symbols of that tag. On the
build machine it is `/opt/vader/stage0.elf`.

To build it from scratch, on Linux or in WSL, with the toolchains that
`main/tools/setup.sh` installs:

```sh
mkdir -p /tmp/reference
git -C /path/to/checkout archive main-reconstruction-v1 main | tar -x -C /tmp/reference
cd /tmp/reference/main
make -j4 verify CROSS=/path/to/gcc12/bin/arm-none-eabi- MH_CC=/path/to/gcc10/bin/arm-none-eabi-gcc \
     ST_DIR=/path/to/STM32F10x/Libraries EF_DIR=/path/to/EasyFlash/easyflash
```

`verify` checks the SHA-256 of `out/main.bin`; `out/main.elf` is the reference.
The tag still builds one file with GCC 10, hence `MH_CC`. `git archive` needs no
worktree. Extract it on Linux, not on Windows: the tag has `main/driver/aux.c`,
and `aux` is a reserved name there. An ELF built with that file renamed differs
from this one only in the file name in its symbol table, which the tests do not
read.

## Running

```sh
make diff REF_ELF=/opt/vader/stage0.elf
```

runs every `test_*.py` here with the image's ELF and the reference ELF as its
two arguments. One file runs by hand the same way, from `main/`:

```sh
PYTHONPATH=tests:tests/diff python3 -B tests/diff/test_diff_smoke.py out/main.elf "$REF_ELF"
```

Environment variables change the inputs, not what counts as a pass:

| Variable | Default | What it does |
|---|---|---|
| `DIFF_RUNS` | 200 | random inputs a generator adds to its fixed ones, where a test does not give its own count |
| `DIFF_SEED` | 7228 | seed of the random inputs; each generator mixes it with its own name |
| `DIFF_SHOW` | 20 | divergences printed before the test fails |

## Reading a divergence

A test that fails prints each case that differs:

```
DIVERGENCE dispatch:5aa5040200000000000000000000000000000000000000000000000000000006
  reference (32 5aa504010000000000000000000000000000000000000000000000000000000521)
  image     (0 212121212121212121212121212121212121212121212121212121212121212121)
Smoke: 1 of 4131 cases differ
```

The first line names the case: what was called and its input, here the request
frame handed to `dispatch_command()`. The next two are what each image gave
back, bytes in hex and numbers in decimal, in the order the test returns them.
For a request that is the count `dispatch_command()` returned and the reply
buffer with one guard byte after it (`21` is `!`, which nothing should touch).
`fault(...)` means the emulator stopped the call: an access outside memory, an
instruction limit, or a return with the stack out of balance.

A divergence is either a regression, which is fixed in the code, or a change
made on purpose, recorded in [divergences.md](divergences.md) in the commit
that makes it. The test is not changed to fit the new image. An entry copies
the three lines above; the test then accepts that case as long as both answers
stay exactly as recorded.

One change can make a whole family of cases differ, such as every short frame
of a command. Its entry has `Cases` in place of `Case`, and each of the three
lines is a Python regular expression that the whole of its text must match:

```
### DV-<n>: <what differs, in a few words>

- Cases: `radio:(?P<command>0[04]):(?P<data>(..){0,3})`
- Reference: `\(1 {command}[0-9a-f]*\)`
- Image: `\(0 {command}\)`
- Commit: `<short hash of the commit that changes the behaviour>`
- Why: <what was wrong in the factory image, and why the new answer is right>
```

In `Reference` and `Image`, `{name}` stands for what the group `(?P<name>...)`
of `Cases` matched, taken literally, so that the rule ties each answer to the
input. A case of the family passes when both answers follow the rule and fails
when either does not. Write the rule as narrow as the change: it accepts every
case it matches, including ones no test sends yet. A case with an entry of its
own is judged by that entry alone.

A test that finds a divergence before it is decided keeps it in a `PENDING`
dictionary of its own, in the same form, and adds it with
`comparison.divergences.update(PENDING)`; a family goes in with
`comparison.families.append(Family(entry))`, where `entry` holds the lines by
name and the heading as `title`.

## Writing a test

[harness.py](harness.py) has what the tests share:

- `Pair()` loads both images from the command line, each into its own
  emulator. Both have `ticks()` and `trace_log()` stubbed and EasyFlash replaced
  by `Storage`, a dictionary keyed by the record's name. `ticks()` answers
  `Pair(now=...)`: a number, or a function for a test that moves the clock on
  between steps. The reference first runs `REFERENCE_SETUP`: the factory image
  registers its command handlers at boot, where this one has a constant table.
- `pair.run(case, records)` puts each image's RAM back as it was after loading,
  fills flash with `records`, calls `case(image, storage)` on the reference and
  then on this image, and returns both results. Return only what crosses the
  boundary; `storage.log` lists the writes and deletes in order.
- `pair.boot(setup, records)` runs `setup(image, storage)` the same way and
  keeps the RAM and the flash it leaves. `pair.run(case, start=start)` then
  starts each image from its own copy, with `records` added to that flash.
  Init code that both images run, such as `device_init()` and
  `load_settings()`, gives a state that no test has to fake.
- `pair.stub(name, function, nargs)` puts the same Python function on both
  images; it gets the image as its first argument. Stub hardware and the other
  side of a boundary, never a function whose RAM state you would then have to
  fake.
- `Comparison(name)` counts cases, checks each pair of results with
  `check(case, reference, image)` and fails the file in `finish()`. The case
  string is the key into divergences.md, so it holds the whole input.
- `request()`, `exchange()`, `payloads()` and `generator()` build frames, send
  them, and make edge and random inputs that come back the same on every run.

Names are those of this image. One that the reference has under another name
goes into [symbols.py](symbols.py), in the section of the test that needs it;
`Pair` checks that both names exist.
