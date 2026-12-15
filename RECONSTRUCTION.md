# Firmware reconstruction notes

See the [quick start](README.md) for build and test commands.

## Factory images

| Reference | Expected SHA-256 |
| --- | --- |
| [OTA_F5_8208_V1048_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) | `b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec` |
| [OTA_F5_Dongle_V0485_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) | `3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519` |

## Regression tests

Run `make -j4 check` for the controller or `make -j4 TARGET=dongle check`
for the receiver with the [test dependencies](tests/requirements.txt)
installed in the active Python environment. Each command needs the matching
factory file. Use `make -j4 check-both` for both suites and the link tests.

Each suite identifies every linked range using the ELF and linker map,
checks the header, padding and CRC, and verifies that changing one byte
invalidates the entire affected range. It then rebuilds the selected target
from just its sources and the shared files in a clean directory. The test
compares complete object files, including symbols and relocations.

Both peers run the [image CRC tests](tests/test_image_crc.py) against a
virtual flash reader. The [controller selector tests](tests/test_selector.py)
check the transmitted report and cache flags against an independent model
for every combination of five state flags and four desktop groups.

The [channel tests](tests/test_routines.py) check both builds against an
independent model. Each peer moves the requested channel to the back of
its scan list and uses the new head to replace the first matching active
channel. The tests also cover reset, duplicate entries and missing channels.

The [settings tests](tests/test_settings.py) supply a 20-byte flash record
and a deterministic random word. Both devices share [platform setup](common/boot.h)
and [ID generation](common/identity.c). When the first word is erased, each
writes just the new four-byte ID. The tests check the distinct defaults and
the receiver's access code calculation.

The [radio setup tests](tests/test_radio_setup.py) execute the linked B80
drivers and check the RX buffer address and size, access code and ordered
register writes. F5 updates only the low byte of each settle time. The
SDK's 16-bit setters would also overwrite the high byte.

Both targets run [USB setup tests](tests/test_usb_setup.py) that check the
endpoint mask, FIFO addresses, callback, pull-up and initial report state.
Both use the same [HID sender](common/usb_hid.h) on EP2. The tests exercise
all four starting slots and every combination of pending groups, including
wheel movement while EP2 is busy or USB reports are disabled.
The [USB command tests](tests/test_usb_commands.py) cover F3 tone control,
invalid operations, the power limit and a busy EP3. They also check the E0
version reply. The controller responds immediately. The receiver sets a
flag and sends the reply from its next input service call.

After both suites pass, `check-both` runs [link tests](tests/test_link.py)
with synthetic radio metadata. The pairing test passes the controller's
request to the receiver and returns its response. It checks the controller
token, the receiver ID and the decision to save a changed ID.

The channel test sends two frames per slot and phase. In this sequence
the receiver changes its tables on the first request and sends the
acknowledgment in its next short reply. The controller then makes the
same change. Slots 0, 3 and 6 stay fixed. The packet counter test follows
a 0xFB report from the controller's transmit buffer to USB EP3, including
counter rollover and a busy endpoint.

The receiver tests exercise DMA slot rotation, pairing, EF forwarding,
XInput filtering, desktop HID reports, busy endpoints, rumble, channel
sampling, command retries and timer wraparound. Both suites use the
[same TC32 test harness](tests/tc32.py) with synthetic inputs and emulated
registers. They do not measure peripheral timing or flash a device.

## Project layout

- [controller/target.mk](controller/target.mk) and [dongle/target.mk](dongle/target.mk)
  select the application, drivers, object order and expected digest. Each build
  has its own objects, dependencies and driver archive.
- [common/](common/) contains the wire formats, [diagnostic reports](common/diagnostics.h),
  [USB setup](common/usb_device.c),
  control transfers and descriptors, queues, desktop reports, [firmware updates](common/update.h),
  [channel hopping](common/hopping.c), [F3 test mode](common/test_mode.c) and CRC code.
  The two applications keep separate entry points, interrupt handlers,
  radio state machines and USB output settings.
- [driver/pm.c](driver/pm.c) replaces only `pm.o` in the SDK driver archive.
  [tools/image-crc.c](tools/image-crc.c) packages the linked image on the host.

Both configurations use the [B80 RF demo flags](https://github.com/telink-semi/tc_platform_sdk/blob/348c538f726e5e8322d531a9d5f2b3400906e1a2/project/tlsr_tc32/B80/.cproject#L1710-L1728),
SDK startup and unmodified [boot.link](boot.link).
The linker rounds the RAM code size up to 256 bytes, placing
flash code at 0x2200 for the controller and 0x2000 for the receiver.

All application sources use the same compiler flags. With
`-fdata-sections`, TC32 GCC emits separate sections for initialized
globals. Their order within an object depends on the section names,
including the variable names. The linker then takes the objects in the
order listed in [controller/target.mk](controller/target.mk) and
[dongle/target.mk](dongle/target.mk).

The [controller state](controller/state.c) is grouped by purpose. The
receiver keeps the [input cache](dongle/reports.c), [radio queue](dongle/tx_queue.c),
[feedback](dongle/feedback.c), [USB replies](dongle/replies.c),
[stick samples](dongle/sticks.c) and [timers](dongle/timers.c) in separate
objects. Merging those files changes the RAM addresses in the rebuilt image.
The first update block is private to [the update handler](common/update.c)
on both targets.

The radio queue carries commands to the controller. The receiver sends
queued USB replies to EP3 and the controller sends its replies to the UART.

The linker allocates COMMON symbols separately. The [object checks](tests/test_bss.py)
use the link map to verify that each named BSS section has one matching variable.

The SDK flags include `-fpack-struct`. Word alignment on selected buffers
and tables affects how TC32 GCC reads and copies them across files.
For example, the controller counts misses in ten 16-bit slots per array.
Both [score_channels](controller/link.c) and [run_cycle](controller/cycle.c)
clear 20 bytes with five word stores. Without the alignment on the array
declarations TC32 emits halfword stores in both functions.
The [ELF checks](tests/test_bss.py) cover base addresses and sizes,
including the UART and radio DMA buffers. The receiver's [pending table](dongle/scheduler.h)
starts on a word boundary. Each entry occupies 51 bytes, with timestamps
at offsets 43 and 47. Aligning the type would change the stride.

Only `driver/pm.c` adds `-fno-inline`. The B80 library's `pm.o` calls
`clock_time` and `irq_disable` as local functions, even though the SDK headers
define them as inline. With inlining enabled, `cpu_wakeup_init` starts at
offset 0x328 in the RAM section. The SDK places it at 0x318.
Both test suites check the shared PM code and relocations against the SDK archive.

The source organization, names and some buffer capacities are inferred.
The `reserved_*` fields account for unidentified RAM. Even a change to a
COMMON symbol name can change the final layout.

The five USB globals in [control.c](common/control.c) follow Telink
[USB_Demo](https://github.com/telink-semi/tc_platform_sdk/blob/348c538f726e5e8322d531a9d5f2b3400906e1a2/demo/vendor/USB_Demo/application/usbstd/usb.c).
Its two unused 32-bit words fit between the one-byte keyboard status and
the eight-byte host command in both images. This is a plausible layout.
Their original names cannot be confirmed. Both releases read eight bytes
for a feature report even when the request length is one.

The [RAM check](tests/test_bss.py) compares object relocations and absolute
pointers in the linked payload, including unaligned pointers. It finds no
direct references to the two words or to the standalone reserved arrays
(290 controller bytes and 242 receiver bytes). The [controller dispatch
tests](tests/test_dispatch.py) and [receiver tests](tests/test_receiver.py)
also watch for guest reads and writes to those ranges, including indexed
accesses. Other paths may still use the memory. BSS sizes are separate
from the packaged image sizes.

Both targets begin the one-second statistics reset with seven halfword
stores in the [same order](common/io_stats.h). The tests check the address,
width and value of every write. The first seven counters, controller slots
7–9 and 11–13, and receiver slot 12 have no known increments. Numeric
suffixes give the zero-based reset position. The name `stats_slot_06`
identifies a shared position. The purpose of that counter is unknown.

| Reset position | [Controller](controller/cycle.c) | [Receiver](dongle/status.c) |
| --- | --- | --- |
| 0–5 | `usb_counter`, `window_events`, `input_stats[0..3]` | Same |
| 6 | `stats_slot_06` | Same |
| 7–9 | `event_count_07` through `09` | `link_events`, `rx_valid_total`, `tx_count` |
| 10 | `rx_bad_checksums` | `rx_frame_irqs` |
| 11 | `unknown_interval_value_11` | `rx_bad_checksums` |
| 12–13 | `unknown_interval_value_12` and `13` | `io_counter_12`, `fast_slot_count` |
| 14 | — | `slow_ticks` |

On both targets the [legacy input state](common/legacy.h) starts 84 bytes
before the USB output buffer. The last known write by `init_input_state`
is at offset 56. The following 27 bytes are marked reserved. Their
ownership in the original source is unknown. The tests check all 256
mode values and verify that the surrounding RAM stays intact.

## How reports travel

1. The controller's [UART interrupt](controller/input.c) calls
   [`parse_input`](controller/input.c) to update the report caches.
   [`prepare_frame`](controller/link.c) uses a queued command if available. Otherwise it
   calls [`select_report`](controller/reports.c) to choose an EE or EF report.
   The timer interrupt starts DMA from the same transmit buffer the main
   loop prepares. The reconstruction preserves this ownership pattern.
2. The dongle alternates between two 80-byte [receive slots](dongle/receiver.h).
   [`rx_done`](dongle/receive.c) hands the next slot to the radio, checks the
   B80 length and CRC flags in the completed slot, then dispatches pairing
   or [data frames](dongle/parse.c). [`route_input`](dongle/route.c) splits
   full EE reports into XInput for EP1 and desktop HID groups for EP2.
   EF reports go into a single buffer for EP3 without an additional
   application checksum check. When forwarding a 0x01 reply, the receiver
   writes its version into bytes 17 and 18, high byte first, and recomputes
   the checksum. Its local 0xE0 reply sends the low byte first.
3. [`service_input`](dongle/input.c) sends the cached reports. A busy
   EP2 leaves a desktop change pending. A busy EP3 retains a queued command
   reply. The EF path clears its pending flag even on a busy EP3. The
   [receiver tests](tests/test_receiver.py) check these cases.
4. In the opposite direction, [`handle_output`](dongle/output.c) stores timed commands (0x57)
   in four slots. Each reuse increments a token so a late acknowledgement
   can be distinguished from a reply to the current request. The scheduler
   favors fewer attempts and breaks ties by age. With one to four active
   slots, the respective attempt limits are 30, 15, 7 and 4. A command
   that reaches a lower limit can become eligible again when another
   slot expires. At 30 attempts or after 30 ms the command is retired.

The [link timer](dongle/status.c) uses a 60,000-tick startup delay and a
2,000-tick disconnect delay. The main loop clears the received frame count
once per second. Until that reset, a single frame keeps refreshing the
disconnect timer. Both timers expire on the tick after reaching zero.
Outside test mode, losing an established link also clears the queues and
motor repeats.

The receiver compares each filtered stick position with the last motion
trigger as an unsigned 16-bit word. A difference above 100 starts a wait.
After more than 1 ms it sends the first adjusted report, followed by up
to 200 steps with alternating +1 and −1 offsets on unclipped axes. The
[tests](tests/test_receiver.py) cover the threshold, a sign change, timer
wraparound and a busy EP1 on the last step.

The [controller](controller/host.c) tracks the state of six targets
in 0x53 reports. Each target selects one or both bits in a pair of
output flags. A 0x57 report with length 27 starts a 50 ms timeout.
When that timer expires the controller clears all output flags.

The [USB feedback path](dongle/rumble.c) translates an eight-byte XInput
output report into a ten-byte radio command. Most motor updates replace
an existing 0xBA command at the front of the queue. The receiver enqueues
AA/AA and BB/BB separately and preserves the previous repeat state, even
when two stop reports are still pending. The wired controller repeats
both pairs continuously. The [receiver tests](tests/test_receiver.py)
cover 160 transitions from idle and active commands. The
[controller tests](tests/test_dispatch.py) check 121 motor pairs.

Both peers use the same [10 ms timer](common/feedback.h)
and repeat every five ticks. On an idle tick the controller resets its
divider and the receiver leaves its divider alone.
A busy queue consumes a finite repeat even when nothing is enqueued.
The receiver tests also check USB reconnect with simulated pull-up and
delay calls.

The [scheduler interface](dongle/scheduler.h) describes the handoff between
the main loop and the radio interrupt. [commands.c](dongle/commands.c)
stages the reply before TX and checks the slot and token on commit.
The [receiver](dongle/route.c) processes the acknowledgement before
dispatching the report, even for three-byte sync frames. A matching
sequence consumes one repeat. At 5,000 consecutive mismatches the
receiver adopts the peer sequence and discards the front command if
the outstanding reply came from that queue.

[scheduler.c](dongle/scheduler.c) picks the next reply and rotates the
desktop endpoints. [pending.h](dongle/pending.h) holds the timeout, retry
and replacement rules shared with [USB output](dongle/output.c).
[reports.h](dongle/reports.h) describes the USB, motion and reconnect states.

The [dispatch build](dongle/dispatch.c) compiles the five report handlers
together. This keeps the functions in flash order and lets TC32 see the
definitions of both `pending` and `input_buffer`. Compiling USB output
separately adds a second address for `pending[0].status` and grows
`handle_output` by eight bytes. Building the radio input path separately
changes the word copies into `input_buffer`. The [clean build test](tests/test_clean.py)
also compiles each source on its own to catch missing includes.

## Queue behavior in the factory images

The [queue tests](tests/test_queue_behavior.py) exercise both releases,
including eight EP0 callbacks per vendor request and a busy EP4.

Both peers store [commands](common/queue.h) in 12-slot queues. The
[slot calculation](common/queue.c) masks the index with 11, so entries
4–7 overwrite entries 0–3 during a burst starting at zero. A full queue
can still return success from `queue_command`. Its duplicate check compares
the header and the first 30 payload bytes of a 32-byte command.

The [vendor path](common/update.c) sends a 64-byte reply when EP4 is free.
When EP4 is busy, `handle_vendor` queues that same frame. On retry,
`flush_vendor` treats the report ID (5) as a length and skips two bytes.
It sends bytes 2–6 and clears the retry timer even if another reply remains.

## Working on changes

The legacy `make exact` target verifies the controller in `out/controller`.
Use `make TARGET=dongle exact` for the receiver in `out/dongle`.

Keep a verified build in `out/` and use a separate output root for experiments.
The `all` target builds and packages the image. The optional `progress` target
compares byte positions with the selected reference using Python.

```sh
make -j4 TARGET=dongle OUT=out/dev all
make TARGET=dongle OUT=out/dev progress
```

Use `TARGET=controller` for the radio processor. The expected digests in
the target makefiles belong to the stock releases.
