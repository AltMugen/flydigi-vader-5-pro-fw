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

## The suites

Each `test_diff_<suite>.py` is a script that runs on its own and prints one
line with its counts, `<Suite>: <n> cases agree, <m> differ as recorded in
divergences.md`. Its docstring says in detail what it sends and
what it compares.

| File | Line | Boundary | What it sends |
|---|---|---|---|
| [test_diff_smoke.py](test_diff_smoke.py) | `Smoke` | `dispatch_command()`, `build_reply()`, the `default_*()` records | framing, a few queries that change nothing, the identity after `device_init()`, the records of a factory reset |
| [test_diff_commands.py](test_diff_commands.py) | `Families`, `Commands` | request frame to reply frame through `dispatch_command()`, the frames the transfers send, what goes to flash | every command byte, length and payload length, broken checksums and sync bytes, every diagnostic group and operation, the multi-frame transfers completed, repeated and broken off, runs of commands, from RAM as loaded and from the state `boot()` leaves with each kind of flash |
| [test_diff_radio.py](test_diff_radio.py) | `Radio` | `output_command(command, data, size)`; the companion's frames through `receive_frame()` and `poll_frame()` | every `RADIO_CMD_*` with short and empty payloads, unknown codes, mode IDs, dry runs, runs of link flags; the link frames of the radio chip; what goes out is the trace, the requests to other modules, the serial frames and flash |
| [test_diff_profiles.py](test_diff_profiles.py) | `Profiles` | XMUL blob through `engine_load()` and `engine_step()`; a mapping record from flash (`cache_load()`) and from the host (`PROFILE_WRITE`) | each format version, the limits of layers, keys, macros and zones, macros let go before their end, truncated and damaged blobs, old profiles that the cache upgrades |
| [test_diff_tilt.py](test_diff_tilt.py) | `Tilt` | XMUL blob through `engine_load()` and `engine_step()` | the motion mappings: tilt to a stick, a stick to the mouse, the axes a layer keeps from the host, the gyro's curve; every field at and past its limits, malformed records, frames of any length |
| [test_diff_pass.py](test_diff_pass.py) | `Pass` | whole passes of `scheduler_step()`: the ADC sums, the motion frame, the display board's report and the host's frames in; the serial frames, the display board's report, the grips' levels, the trace and flash out | the triggers' travel in calibration sessions ended in each way, stored limits, local remapping and turbo by gesture, the gyro and accelerometer through the bias and the mapping over the cable, Bluetooth and the raw state, runs of everything at once |
| [test_diff_usb.py](test_diff_usb.py) | `USB` | USB packets through `usb_interrupt()`; what goes out is the answer to the host and the erases and writes of flash | whole updates, offsets and sizes at the edges of the slot and past them, report lengths and IDs, reports broken off, flash failures, commands out of order |
| [test_diff_input.py](test_diff_input.py) | `Input` | `process_sticks()` with an opaque calibration, a calibration session, `Curve8` curves, the motion sensor on SPI, `TriggerProgram` | edge values of the axes, jitter, limits and centering, sessions with and without a stored record, curves at their edges, sensor traffic and frames, trigger programs and travel |

`Families` is not a comparison: [test_diff_commands.py](test_diff_commands.py)
first checks on made-up entries that a family entry accepts the cases its rule
describes and nothing else.

A function whose arguments differ between the images is compared through the
nearest caller whose form is the same, and the docstring of the suite says
which: `load_mapping()` and its like in
[test_diff_profiles.py](test_diff_profiles.py), the triggers' travel during a
calibration session, local remapping and the motion's way to the report in
[test_diff_pass.py](test_diff_pass.py).

### Adapters in the input suite

A raw sample has no format of its own, so [test_diff_input.py](test_diff_input.py)
compares through functions that take and give the same thing in both images.
Two calls differ only in how their arguments are packed. Their callers keep
state that cannot be compared, so the suite calls each image's own form and
compares what comes out:

- One pass of the calibration session (`session_pass()`) is
  `calibration_update(ms, NULL)` in the reference and
  `calibration_handle_requests()` then `calibration_track(ms, NULL)` here.
- One millisecond of the trigger players (`render_step()`) is
  `render_effect(lt, rt, lt_out, rt_out, left_out, right_out)` in the
  reference and `player_render(travel, out)` here.

Both return 0 or 1 and fill the same samples. The calibration a session works
on is the first member of `calibration` in the reference and of `axis_state`
here; the suite reads it by symbol and treats it as an opaque buffer.

## The reference image

The reference is the ELF of the tag `main-reconstruction-v1`, which builds the
factory image 7.2.2.8 byte for byte and carries the symbols of that tag. On the
build machine it is `/opt/vader/stage0.elf`.

`make diff-main`, run from the top of the repository on Linux or in WSL, builds
it into `work/` when it is missing and runs these tests with it;
[tools/reference.sh](../../../tools/reference.sh) is the script that does.

To build it by hand, with the toolchains that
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

Environment variables change which cases run, not what counts as a pass:

| Variable | Default | What it does |
|---|---|---|
| `DIFF_RUNS` | 200 | random inputs a generator adds to its fixed ones, where a test does not give its own count |
| `DIFF_SEED` | 7228 | seed of the random inputs; each generator mixes it with its own name |
| `DIFF_SHOW` | 20 | divergences printed before the test fails |
| `DIFF_PART` | 1/1 | `i/n`: run only the i-th of n parts of a long suite |

The default run takes a few minutes in all. `DIFF_RUNS=2000` adds random
inputs for a longer run; the fixed inputs and the edge values stay the same.
A case prints its whole input, and the same `DIFF_SEED` and `DIFF_RUNS` give
the same cases again.

`DIFF_PART=1/3`, `2/3` and `3/3` split a suite that takes long between three
processes. The text of a case decides its part, so each case runs in one of
them and in no other, and the counts of the parts add up to the count of the
whole suite. The suites that ask `comparison.takes()` before they run a case
can be split: `Commands`, `Pass` and `Profiles`. The others run whole in
every part.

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
that makes it. The test is not changed to fit the new image.

## divergences.md

Every suite reads the same [divergences.md](divergences.md). An entry is a
level-3 heading, `### DV-<n>: <what differs>`, followed by lines that start
with `- Case:`, `- Cases:`, `- Reference:`, `- Image:`, `- Commit:` and
`- Why:`. The harness reads only these lines; the text between entries and
inside code fences is for the reader. `Commit` names the commit that changes
the behaviour, and `Why` says what was wrong in the factory image and why the
new answer is right.

An entry for one case copies the three lines above into `Case`, `Reference`
and `Image`; the test then accepts that case as long as both answers stay
exactly as recorded.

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
case it matches, including ones no test sends yet, in any suite. Start
`Cases` with the word that begins the cases of its suite, such as `command:`
or `load:`, so that it cannot match a case of another. A case with an entry of
its own is judged by that entry alone.

An entry that no case matches any more is not reported; remove it when the
change it records is undone. A case that has an entry passes as well when both
images answer the same, except in the USB suite, where it fails: there it
would mean that this image has lost a check that the factory loader lacks.

A test that finds a divergence before it is decided keeps it in a `PENDING`
dictionary of its own, in the same form, and adds it with
`comparison.divergences.update(PENDING)`; a family goes in with
`comparison.families.append(Family(entry))`, where `entry` holds the lines by
name and the heading as `title`. `parse_divergences(text)` turns text in the
form of divergences.md into both. Such entries move to divergences.md once
the divergence is decided, and the dictionary goes with them.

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
  fake. `image.stub()` does the same on one image, for a function that the
  other image does not have. A later stub of the same function replaces the
  earlier one.
- `pair.trace(function)` hands each trace line to `function(image, text,
  *args)` in place of the stub that drops them; `text` is the format string
  and `args` the three register arguments after it. The host reads the trace,
  so a suite whose boundary writes it compares it.
  [test_diff_radio.py](test_diff_radio.py) shows how to read the arguments
  that a long format passes on the stack.
- `image.set_mode(mode, transport)` sets the connection mode and the
  transport with the image's own setters: the reference keeps them in its
  link state as well as in the status, this image only in the status.
- `pair.map_peripherals()` maps the peripheral registers as plain memory on
  both images, for code that touches one on its way, such as a chip-select
  pin. Without it any access there is a fault, which is what a test wants
  unless it says otherwise.
- `Comparison(name)` counts cases, checks each pair of results with
  `check(case, reference, image)` and fails the file in `finish()`. The case
  string is the key into divergences.md, so it holds the whole input.
  `takes(case)` is false for a case that `DIFF_PART` leaves to another
  process; a long suite asks it before it runs the case.
- `request()`, `exchange()`, `payloads()` and `generator()` build frames, send
  them, and make edge and random inputs that come back the same on every run.

Names are those of this image. One that the reference has under another name
goes into [symbols.py](symbols.py), in the group of the test that needs it,
with a comment if the two differ in anything but the name; `Pair` checks that
both names exist. A pair says that the functions take the same arguments and
answer the same way; a function whose signature changed is compared through
its caller instead.

## Adding a suite

1. Pick a boundary whose format is the same in both images: a frame, a flash
   record, a profile blob, or a function with the same arguments and result.
   Say in the docstring what is sent, what is compared and what is left out
   and why.
2. Write `test_diff_<suite>.py`. Its `__main__` makes a `Pair()` and a
   `Comparison("<Suite>")`, runs its checks and ends with
   `comparison.finish()`. `make diff` picks up every `test_*.py` here.
3. Make every case string start with a word of its own, followed by the whole
   input, so that it is a key into divergences.md that no other suite uses.
4. Draw random inputs from `generator("<name>")` and size them with `runs()`,
   so that `DIFF_SEED` and `DIFF_RUNS` apply. Keep the default run of the
   suite under a minute.
5. Run it against the reference. A divergence it finds is either a regression
   in this image or a change on purpose; record it as above. A suite that
   agrees on nothing is more likely comparing something whose form changed.
