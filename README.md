# Flydigi Vader 5 Pro firmware

Two C reconstructions target the Telink B80. The controller build covers its
radio processor. The dongle build covers the USB receiver. Both reproduce the
complete factory image, including the header, alignment, CRC and original bugs.

| Target | Version | Command | Output | Bytes |
| --- | --- | --- | --- | ---: |
| [Controller radio](controller/) | 1.0.4.8 | `make -j4 controller` | `out/controller/F5-RF-1048.bin` | 27,380 |
| [USB receiver](dongle/) | 0.4.8.5 | `make -j4 dongle` | `out/dongle/F5-Dongle-0485.bin` | 27,028 |

## Build

Use GNU Make, a POSIX shell, a host C99 compiler and `sha256sum`. The two
targets share the SDK and compiler. Set these variables if your paths differ.

| Variable | Dependency | Default |
| --- | --- | --- |
| `F5_SDK` | [Telink platform SDK 1.5.0](https://github.com/telink-semi/tc_platform_sdk/tree/348c538f726e5e8322d531a9d5f2b3400906e1a2) | `../tc_platform_150` |
| `F5_BIN` | [TC32 GCC and binutils for Linux](https://doc.telink-semi.cn/tools/vsc/linux/toolchains/tc32_130_Linux.tar.xz) | `../toolchain/tc32/bin` |

Set `PACKAGE_TYPE` to `FLASH_PACKAGE` in the SDK's
`demo/vendor/common/B80/calibration/calibration.h`. Verify the Linux compiler
archive before extracting it. The file `tc32_130_Linux.tar.xz` is 15,498,404
bytes with SHA-256
`2e0b68634c6eca40f660b934665506f6295b03a8fc3c0019aaca19e620de0b59`.
The compiler in this archive reports `4.5.1.tc32-elf-1.5`.

Build both targets from the repository root.

```sh
make -j4 both
```

Each named target checks its SHA-256. No factory images, Python packages,
captures or decompiler are needed to build. The Windows wrapper accepts
the same targets, for example `.\make.ps1 -j4 both`.

The original `make exact` command still builds and verifies the controller.
Its output directory moved from `out/make-exact` to `out/controller`.
Use `make TARGET=dongle exact` for the receiver. Use a new output root
for a clean build after changing toolchains or SDKs.

```sh
make -j4 OUT=out/clean both
```

## Verify

For a byte comparison, place the two factory files next to the checkout or
specify their paths with `CONTROLLER_REFERENCE` and `DONGLE_REFERENCE`.

| Reference | Expected SHA-256 |
| --- | --- |
| [OTA_F5_8208_V1048_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_8208_V1048_1130.bin) | `b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec` |
| [OTA_F5_Dongle_V0485_1130.bin](https://api-web.cdn.flydigi.com/devicefirmwares/2026/12/02/OTA_F5_Dongle_V0485_1130.bin) | `3116de578957f4745b794a75a412ab9ef6d098e3da4d639889bedc4e9edd2519` |

`make -j4 verify` checks both digests and compares each output to its
reference with `cmp`. It also compares `boot.link` to the SDK copy.

### Regression tests

The optional suites use Python 3.10 or newer with Unicorn 2.1.4 and
Capstone 5.0.9. Install the pinned packages in your Python environment and
run the checks with both reference paths configured.

```sh
python -m pip install -r tests/requirements.txt
make -j4 check                 # controller
make -j4 TARGET=dongle check   # USB receiver
make -j4 check-both            # both suites
```

Each suite identifies every linked range using the ELF and linker map,
checks the header, padding and CRC, and verifies that changing one byte
invalidates the entire affected range. It then rebuilds the selected target
from just its sources and the shared files in a clean directory. The test
compares complete object files, including symbols and relocations.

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

Initialized receiver globals use ordinary C definitions and the SDK's
`-fdata-sections`. This applies to the [boot defaults](dongle/entry.c),
[pairing code](dongle/pairing.c), [radio queue](dongle/tx_queue.c) and
[USB queue](dongle/replies.c).
TC32 GCC can reorder these sections when symbol names or translation
units change. The receiver sends queued replies to USB EP3. The controller
sends them to its UART.

Both applications use the compiler's per-variable BSS sections and the
linker's COMMON allocation. The [object checks](tests/test_bss.py) verify
that each named BSS section has one matching variable before linking.
File boundaries and some names were chosen to reproduce the observed
order. The original source file organization is unknown.

The SDK flags include `-fpack-struct`. Word alignment on selected buffers
and tables affects how TC32 GCC reads and copies them across files.
The tests check these base addresses in each linked ELF. The receiver's
pending command table starts on a word boundary and still uses a 51-byte
stride.

Only `driver/pm.c` adds `-fno-inline`. The B80 library's `pm.o` calls
`clock_time` and `irq_disable` as local functions, even though the SDK headers
define them as inline. This flag reproduces those calls using the SDK headers.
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

Both targets begin the one-second statistics reset with six halfword
stores in the [same order](common/io_stats.h). The tests check the entire
sequence against the linked symbols, including the width and value of each
write. The first six counters and seven more on the controller have no
known increments. The same holds for receiver slots 6 and 12. Their
names are provisional. Numeric suffixes give the zero-based reset position.
The choice of names also affects BSS order.

| Reset position | [Controller](controller/cycle.c) | [Receiver](dongle/status.c) |
| --- | --- | --- |
| 0–5 | `usb_counter`, `window_events`, `input_stats[0..3]` | Same |
| 6–9 | `event_count_06` through `09` | `interval_io_slot_06`, `link_events`, `rx_valid_total`, `tx_count` |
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
3. [`service_input`](dongle/scheduler.c) sends the cached reports. A busy
   EP2 leaves a desktop change pending. A busy EP3 retains a queued command
   reply. The EF path clears its pending flag even on a busy EP3. The
   [receiver tests](tests/test_receiver.py) check these cases.
4. In the opposite direction, `handle_output` stores timed commands (0x57)
   in four slots. Each reuse increments a token so a late acknowledgement
   can be distinguished from a reply to the current request. The scheduler
   favors fewer attempts and breaks ties by age. Commands expire after 30 ms.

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

The [USB feedback path](dongle/scheduler.c) translates an eight-byte XInput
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

The reply selector and the USB output handler share a translation unit
with the pending table. Moving either to another file changes how TC32
GCC addresses the table and changes the image.

## Working on changes

Keep a verified build in `out/` and use a separate output root for experiments.
The `all` target builds and packages the image. The optional `progress` target
compares byte positions with the selected reference using Python.

```sh
make -j4 TARGET=dongle OUT=out/dev all
make TARGET=dongle OUT=out/dev progress
```

Use `TARGET=controller` for the radio processor. The expected digests in
the target makefiles belong to the stock releases.
