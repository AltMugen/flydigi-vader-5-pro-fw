# Firmware reconstruction notes

[Quick start](README.md) · [Modified builds](#working-on-changes) · [Memory layout](#project-layout) · [Report flow](#how-reports-travel)

## Factory images

Run from the repository root to compare both builds byte for byte and check
[boot.link](boot.link) against the SDK. If you have the files elsewhere, set
`CONTROLLER_REFERENCE` and `DONGLE_REFERENCE` and skip the downloads.

```sh
(
  set -e
  base=https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02
  for file in OTA_F5_8208_V1048_1130.bin OTA_F5_Dongle_V0485_1130.bin; do
    curl -fL "$base/$file" -o "../$file"
  done
  make -j4 verify
)
```

| Target | Bytes | Expected SHA-256 |
| --- | ---: | --- |
| [Controller](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) | 27,380 | `b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec` |
| [Receiver](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) | 27,028 | `3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519` |

## Regression tests

Use both factory files and Python 3.10+ with `venv` (`python3-venv` on Debian and Ubuntu).

```sh
python3 -m venv work/venv
work/venv/bin/python -m pip install -r tests/requirements.txt
make -j4 PYTHON=work/venv/bin/python check-both
```

Replace `check-both` with `check-controller` or `check-dongle` to test one image.
Each suite [rebuilds from source](tests/test_clean.py) and compares objects,
including relocations. The [link tests](tests/test_link.py) cover pairing,
channel changes and packet counters. The [emulator](tests/tc32.py) uses
synthetic inputs and registers. Hardware timing remains unverified.

## Working on changes

Keep the verified images in `out/`. Use `all` to build a modified image without
the stock hash check. Use `progress` with a factory file to count matching bytes.

```sh
make -j4 TARGET=dongle OUT=out/dev all
make TARGET=dongle OUT=out/dev PYTHON=python3 progress
```

Use `TARGET=controller` for the radio processor. Pick a fresh `OUT` directory
when switching SDKs or compilers.

## Project layout

Both targets use the [B80 RF demo flags](https://github.com/telink-semi/tc_platform_sdk/blob/348c538f726e5e8322d531a9d5f2b3400906e1a2/project/tlsr_tc32/B80/.cproject#L1710-L1728)
and SDK startup. Flash code starts at 0x2200 on the controller and 0x2000 on the receiver.

- **RAM layout.** With `-fdata-sections`, renaming globals, merging files or
  changing link order in [controller/target.mk](controller/target.mk) or
  [dongle/target.mk](dongle/target.mk) can shift addresses. Names and file
  boundaries are inferred. [RAM tests](tests/test_bss.py) check sizes, alignment
  and references. Treat `reserved_*` as unidentified memory.
- **Alignment.** The SDK uses `-fpack-struct`. The [channel counters](controller/state.h)
  need word alignment for 32-bit clears. Only the base of the [pending table](dongle/scheduler.h)
  is word-aligned. Each entry spans 51 bytes with timestamps at offsets 43 and 47.
- **Receiver.** [dispatch.c](dongle/dispatch.c) compiles five handlers together
  to preserve flash order and accesses to `pending` and `input_buffer`.
  Compiling USB output separately adds eight bytes to `handle_output`.
- **Power management.** [driver/pm.c](driver/pm.c) replaces only `pm.o` in the
  SDK archive. Its `-fno-inline` keeps `cpu_wakeup_init` at RAM section offset
  0x318. [PM tests](tests/test_pm.py) compare the shared code and relocations.

## How reports travel

| Path | What to follow |
| --- | --- |
| Controller → radio | [UART input](controller/input.c) updates the caches. [Frame preparation](controller/link.c) gives queued commands priority over [EE and EF reports](controller/reports.c). |
| Radio → USB | [RX](dongle/receive.c) rotates two 80-byte DMA slots. [Routing](dongle/route.c) splits EE into XInput on EP1 and desktop HID on EP2. EF goes to EP3. |
| USB → radio | [USB output](dongle/output.c) stores 0x57 commands in four slots. The [scheduler](dongle/scheduler.c) selects a reply. The [radio interrupt](dongle/commands.c) stages it and checks the slot token on commit. |

[Retry selection](dongle/pending.h) favors fewer attempts, then older requests.
With one to four active slots, the attempt limits are 30, 15, 7 and 4.
A lower limit can rise when another slot expires. Requests retire after
30 attempts or a 30 ms timeout.

## Queue behavior in the factory images

These quirks are preserved for byte-for-byte builds.

- [Command queues](common/queue.c) index 12 slots with `i & 11`.
  Entries 4–7 overwrite 0–3. A full queue can still report success.
- On a busy EP3, [USB input](dongle/input.c) keeps queued replies and
  clears the pending EF report. A busy EP2 leaves desktop changes pending.
- [Vendor replies](common/update.c) normally send 64 bytes on EP4. After a
  busy endpoint, the retry treats report ID 5 as a length and sends bytes 2–6.
- [Receiver rumble](dongle/rumble.c) queues AA/AA and BB/BB separately and
  preserves the previous repeat state. The [wired controller](controller/host.c)
  repeats both continuously.
