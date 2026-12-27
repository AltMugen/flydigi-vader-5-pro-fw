# Protocol notes

What the three processors say to each other and to the PC, and where each fact
comes from. The radio chip in the controller talks to the main MCU over UART, to the
receiver over 2.4 GHz and to a PC over USB when the cable is plugged in. The
receiver talks to the controller over the radio and to the PC over USB.

Sources:

- **code** — this repository; the layouts live in [protocol.h](../telink/common/protocol.h).
- **main** — the main MCU's firmware in [main/](../main/). Its names are this
  project's own, since the factory image has none.
- **openflydigi** — <https://github.com/mkaliaha/openflydigi>, `PROTOCOL.md`.

Anything not marked otherwise is from the code.

## The 32-byte frame

Every command and report is one 32-byte frame, on UART, in the radio payload
and in the USB reports alike.

| Offset | Meaning |
| --- | --- |
| 0, 1 | `5A A5` |
| 2 | command |
| 3… | payload |
| 31 | sum of bytes 2 to 30, modulo 256 |

Host commands put a length in byte 3. It counts the payload plus two
(openflydigi). The chips here do not check it, except where noted below.

A few replies use a shorter checksum and zero padding: `F3` puts it in
byte 8 and `E0` sums bytes 2 to 8 into byte 9.

## Commands the Telink chips act on

| Command | Name in the code | Handled by |
| --- | --- | --- |
| `EE` | `CMD_INPUT` | both, see below |
| `EF` | `CMD_DINPUT` | forwarded; the receiver keeps the latest one |
| `BA` | `CMD_XINPUT_RUMBLE` | built by the chip from an XInput motor report |
| `E0` | `CMD_VERSION` | answered by the chip itself |
| `F3` | `CMD_MODE` | radio test mode: tone, power, channel |
| `F8`, `F9` | `CMD_CHANNEL_STATS`, `CMD_CHANNEL_REPORT` | channel statistics |
| `FA` | `CMD_REPORT_STATS` | report statistics |
| `FB` | `CMD_PACKET_COUNTS` | sent and received packet counts |
| `01` | `CMD_DEVICE_INFO` | passed on; the receiver adds its version to the reply |
| `12`, `53`, `57` | see "Haptics" | passed on, with special delivery rules |

Everything else that starts with `5A A5` is passed to the main MCU unchanged
and its reply is passed back.

The receiver requires all 32 bytes of an `EE` or `EF` report and at least
20 bytes for raw XInput, excluding the two radio trailer bytes. A shorter
report still carries the link acknowledgement and leaves pending USB input
unchanged.

### `EE`: input and link control

Byte 3 selects the format.

| Byte 3 | Direction | Meaning |
| --- | --- | --- |
| `01` | main → radio | XInput report in bytes 4 to 23. Used only on the cable. |
| `04` | main → radio | Start a new pairing. The radio chip forgets the receiver. Main sends it on its pairing signal. |
| `06` | both | Stick resolution code in byte 4, see below. |
| `10` | main → radio | Full input, 28 bytes, see below. |
| `20` | main → radio | Byte 4 switches the USB pull-up on or off. |
| `F0` | radio → main | Link status, see below. |

**Stick resolution.** Codes 1 to 5 mean 8, 10, 12, 9 and 11 bits (main). The
radio chip masks the low bits of each axis accordingly (`telink/common/axes.c`). Main
sends its setting when the link comes up and answers a request with byte 4
equal to 1.

**Link status.** Byte 4 is the transport, 1 for USB and 2 for radio. Byte 5 is
the peer state: 0 unsynced, 1 synced, 2 no receiver. Bytes 6 and 7 are the
radio firmware version. Main stores the version and drives its pairing state
and the display from this frame (main).

**Full input.** Offsets are from byte 3 of the frame.

| Offset | Field |
| --- | --- |
| 0 | `10` |
| 1 | groups present: 1 gamepad, 2 mouse, 4 keyboard, 8 consumer keys, 16 system keys |
| 2, 3 | XInput buttons |
| 4 | M1 to M6, Menu and Mode, one bit each from bit 0 (main) |
| 5 | mouse wheel (main) |
| 6, 7 | left and right trigger |
| 8 to 15 | left X, left Y, right X, right Y, 16 bits each |
| 16 | mouse buttons |
| 17 to 20 | mouse X and Y movement |
| 21 | keyboard modifiers |
| 22 to 24 | three keys |
| 25 | consumer keys, one bit per usage of USB report 4 |
| 26, 27 | system keys, 14 bits of USB report 5 |

### `EF`: DInput report

Sent by main in place of the full input when the host asked for it (main).
The radio chip forwards it without reading it.

| Offset in frame | Field |
| --- | --- |
| 3 to 10 | left X, left Y, right X, right Y, signed 16 bits |
| 11 to 14 | buttons |
| 15, 16 | triggers |
| 17 to 22 | gyroscope: the turn about each of the accelerometer's axes |
| 23 to 28 | accelerometer: across the controller, along it, up |
| 30 | flags: 1 raw axes, 2 right trigger digital, 4 left trigger digital |

SDL reads both sensors with one mapping, so they have to share their axes. The
factory image sends the gyroscope as the sensor's sample has it, the turn about the
vertical first, and a host takes it for a turn about another axis. Measured with
[dinput_capture.py](../main/tools/dinput_capture.py): a quarter turn flat on a table
shows on the first gyroscope axis of the factory order, while gravity stays on the
third axis of the accelerometer.

### Haptics

| Command | Payload from byte 4 | Notes |
| --- | --- | --- |
| `12` vibration | left and right grip, left and right trigger | No reply. The levels last 100 ticks without a repeat, or 2250 ms once a trigger had one (main). |
| `53` haptic mode | area, channel, mode, parameters | Reply carries a status. |
| `57` haptic stream | flags, then samples | At least 25 payload bytes, so byte 3 is 27. No reply. |
| `BA` XInput rumble | low and high frequency motor at bytes 3 and 4 | Main stops the motors itself after 100 ticks without a repeat (main). |

The factory image 7.1.5.4 drove the trigger motors by the last two bytes of `12`,
and 7.2.2.8 reads them and does nothing with them, so a trigger only repeats a
grip. SDL sends all four levels to either. Main takes a trigger's level for the
side whose mode in the profile is the one that follows the rumble, through that
side's curve, and plays it whether or not the trigger is pressed: 27% of the duty
for the lowest level to 81% for the highest, with a boost for the first 30 ms, as
7.1.5.4 did, and 0 stops the motor. A trigger that is off or plays a program in the
profile stays as the profile has it, where 7.1.5.4 let the host's level through.
While a host sends 0 for both triggers they repeat the grips, as in 7.2.2.8, so a
game that knows nothing of them loses nothing. Its first level for a trigger makes
0 a stop, until the levels end. `BA` has no levels for the triggers, and after it
they repeat the grips again.

Fields of `53` (main):

- **area** — 0 stores the mode in the active profile, 1 overrides it until the
  stream stops.
- **channel** — 0 left, 1 right, 2 both; add `10` for the grip motors, without
  it the trigger motors.
- **mode** — triggers: 0 off, 1 program, 2 wave, 3 stream, 4 effect. Grips:
  0 off, 1 wave, 2 stream.

The radio chip in the controller watches `53` with area 1. While any motor is
in a stream mode it drops XInput motor reports from the host, so that a game's
rumble does not fight the stream. The flags clear 50 ms after the last `57`.

The receiver delivers the three commands differently: `12` replaces any
earlier undelivered `12`, `57` goes into a four-slot table and is sent once,
and everything else is queued.

### Commands main handles

Passed through by the Telink chips (main). Listed here so that a capture can be
read.

| Command | Meaning |
| --- | --- |
| `01`, `04`, `07`, `0F` | versions, serial number, mapping version, product |
| `10`, `1C` | read and claim control by a third-party program |
| `11` | DInput reports on or off |
| `1D`, `1E` | reboot, power off |
| `1F` | service request: `0` Main update mode, `1` radio update mode, `2` probably an update mode of the display board, see "Not understood yet" |
| `20` | key events |
| `A0` | options |
| `A1` to `A4`, `A7`, `AF` | profile list, select, read, write, save, reset |
| `FA`, `FE` | factory command, change model |

## Radio

One packet is a length byte, a kind byte and a body.

| Kind (low 4 bits) | Body |
| --- | --- |
| 1 pairing | receiver ID and controller token, 32 bits each |
| 2 data | a 32-byte frame, then the sequence byte and the hop status byte |

Bit 7 of the kind byte marks a fast frame. During synchronisation a data
packet carries `AA` in place of the frame.

Pairing uses a fixed access code built from `39517695` and tag `71`. Data
packets use the receiver's own ID with tag `77`. The controller echoes the
receiver's sequence number in the penultimate byte.

There are ten data channels chosen from a list of fifteen. The controller
counts misses per channel and replaces one that reaches 160. The hop status
byte carries the handshake for that change; it uses the values `F0` and `AB`
and toggles bit 7. The exact sequence is not written down here yet.

The controller sends about once a millisecond and the receiver answers in the
same slot. The receiver restarts its 1 ms timer on each valid frame so that
its tick falls 380 µs after it.

## USB

Endpoints: 1 XInput in, 2 keyboard, mouse, consumer and system reports, 3 the
32-byte frames to the host, 4 vendor reports, 5 XInput out, 6 the 32-byte
frames from the host.

An XInput motor report (`00 08 …`) is wrapped into `BA` and repeated every
50 ms while a motor runs, then twice more after both stop.

### Firmware update

#### The Telink chips

Vendor reports are 64 bytes: report ID 5, a command, a 16-bit length, data.

| Command | Meaning |
| --- | --- |
| 1 | Device information: signature and CRC of the running image |
| 2 | Update. Length `FF01` begins, `FF02` ends, anything else is data |

A data report carries up to three blocks of 20 bytes: a 16-bit index, 16 bytes
and a CRC-16 (polynomial `A001`, start `FFFF`) over the first 18.

The flash holds two 64 KiB slots. The image goes into the idle slot, with its
first 16 bytes written last. At the end the chip checks the CRC of the whole
image, erases the marker `KNLT` at byte 8 of the old slot and restarts. A
session that takes longer than 120 s ends with status 13. Other statuses: 1 bad
index, 3 bad block CRC, 4 header read-back failed, 7 bad image CRC, 9 bad
length, 10 missing marker, 11 bad image size.

#### Main

In the update mode Main shows its own USB device, `0483:5720`, "MH Offline
Downloader". It takes HID feature reports on the control endpoint. All numbers
are little-endian. The code is in
[main/usb/features.c](../main/usb/features.c).

| Report | Bytes after the ID | Set | Get |
| --- | --- | --- | --- |
| 1 | 8 | Offset into the spare slot, 32 bits | The offset, and a byte that is 1 while flash is written |
| 2 | 62 | A 16-bit size of at most 60, then the bytes to write at the offset, which must be even | 60, then the next 60 bytes of the slot |
| 3 | 12 | The activation record | The stored record |
| 4 | 4 | Erase this many bytes from the offset on | |
| 5 | 4 | Restart the controller | |

Reading and writing both move the offset on. The host is not told that a write
failed; it finds out by reading the slot back.

A report takes effect at the end of its own transfer, after the status packet.
One that the host breaks off before that is forgotten at the next request or
bus reset. A host may pad a report, up to 128 bytes with the ID; one that is
shorter than the table says or longer than that is stalled. The flasher sends
every report as 63 bytes. The first byte of the data has to be the ID that the
request names, or the status stage stalls and nothing is carried out.

The first byte of an answer is not the ID that the host asked for but the first
byte of the last report that it sent. The factory loader does the same, and the
flasher does not look at that byte.

The activation record is a magic word, the CRC and the length of the image, 32
bits each. The boot code evaluates it, and the boot code is not part of this
project. The flasher writes `A5 A5 A5 A5` and a CRC-32/MPEG-2: polynomial
`04C11DB7`, start `FFFFFFFF`, not reflected, no final XOR.

## Behaviour kept from the factory builds

Both factory images behave this way and this firmware does the same.
[test_queue_behavior.py](../telink/tests/test_queue_behavior.py) records the
first one.

- [Vendor replies](../telink/common/update.c) normally send 64 bytes on EP4. After a
  busy endpoint the retry sends only bytes 2 to 6.
- [Receiver rumble](../telink/dongle/feedback.c) queues `AA AA` and `BB BB`
  separately. The [wired controller](../telink/controller/host.c) repeats both
  continuously.

## Not understood yet

None of the three sources explains what is listed here.

### The Telink chips

These most likely come from Flydigi's PC software, so a USB capture would be
the way to settle them.

- The controller forwards host reports starting `AA AB 11` (`telink/controller/reports.c`).
- The receiver re-enumerates on USB after three XInput motor reports with the
  values `AB BA`, `BA AB`, `AB BA` (`telink/dongle/output.c`).
- XInput motor values `AA AA` and `BB BB` skip the repeat logic (`telink/dongle/feedback.c`).
- When USB becomes active the receiver queues motor values `30 30` with 254
  repeats (`telink/dongle/feedback.c`).
- A receiver ID of 32 is rejected as unpaired (`telink/controller/link.c`).
- The bytes `00 02 FE` in the receiver's `FA` report (`telink/dongle/cycle.c`).

### Main

On the wire:

- Service request `2` of command `1F` (`main/system/stage.h`). The code calls
  it a power off, a name from the reconstruction. Its sequence powers the
  display board, sends it a request, waits until the board answers again and
  restarts the controller, which looks like an update of the board's chip.
  Nobody has tried it.
- Command `D0`, which Main drops without a reply (`main/protocol/transport.c`).
  On Flydigi pads with a screen it starts the upload of a picture
  (openflydigi). Whether the PC software sends it to this model is not known.
- The third and fourth byte of `12`. Main only writes them to its trace
  (`main/protocol/rumble.c`).
- The numbers 5, 4 and 1 that Main sends as `45 01` in the reply to `01`
  (`main/system/device.c`). They may be the types of the chips.
- The first two bytes of the serial number, `14 20`. Other Flydigi models have
  the same two (openflydigi; `main/system/device.c`).
- Link state 3 in the pairing byte of the display board
  (`main/system/modes.h`). Main treats it as not connected.
- Cable state 1 of the display board (`main/system/companion_power.h`). 0 is
  nothing on the cable and 2 is a USB host.
- The commands `00`, `04`, `31` to `35` and `3F`, which Main carries
  out only for an injection (`main/protocol/radio_commands.c`): what sent them
  in the factory's design, and why only every 50th `04` is looked at.
- Injected event 17 (`main/protocol/injection.c`). Main checks an
  injected event and drops it. The factory image also raises the other ones by
  itself, into an empty function, and never raises 17.

On the board:

- What PB7 of Main drives (`main/driver/board_pins.h`). By its levels it is the
  wake input of the radio chip, not a switch of the USB cable.
- What PC14 and PA14 of Main switch (`main/driver/power_pins.h`), perhaps the
  USB lines between the radio chip, Main and the display board.
- What PC15, PB2 and PA13 of Main switch (`main/driver/board_pins.h`). They are
  high while the controller works and low in the processor's standby. PC15 may
  enable the motor drivers.
- Why Main turns the pull-ups of two of the three mode switch inputs into
  pull-downs before standby (`main/driver/pins.c`).
- Registers `06` and `08` of the SC7I22 motion sensor, and `30` in its bank
  `8C` (`main/driver/imu.c`).
## Optional F5 lighting records

Build Main with `make main DYNAMIC_LIGHTING=1`. The usual A3 read, A4
upload and A7 save operations carry these additional active records.
Probe the record sizes and capabilities before writing. The settings are
global across slots. Standard lighting writes return control to the stock
renderer. There is no new USB interface.

| Kind | Bytes | Contents |
| --- | ---: | --- |
| 8 | 137 | LTCF v2, ten RGB backgrounds, tilt, mask, battery and timing |
| 9 | 97 | LTRX v1, eight 11-byte slots |
| 10 | 329 | LANT v1, one 320-byte Animation |
| 11 | 8 | Read-only LSTA v1, owner, dirty and flags |

The first three records have four ASCII magic bytes, a version, a little-endian
payload size and a little-endian CCITT CRC16 of the payload (initial 0xffff).
See [the codec](../main/lighting/dynamic.c) for byte order and validation.
LSTA owners 0, 1 and 2 mean stock, dynamic and autonomous playback.
Flag bit 0 means the last save failed. Bit 1 advertises the extended layers.

An LTRX slot carries kind, 32-bit physical button mask, RGB, brightness
(0–100) and a nonzero 16-bit duration in milliseconds. Kinds 0–4 are off,
switch, fade, edge wave and center wave. Kinds 5 and 6 show travel as a
bar or a half-strip tint, using LT and RT bits 12 and 13 only. Their duration
is ignored after validation. Kind 7 temporarily shows battery level on a
rising edge, even if the steady charge mode is off. Mode is bit 25.
LTCF charge mode 4 draws battery below the dot even when unplugged.
Layout 2 fills symmetric pairs from the middle, or from the edges if reversed.
