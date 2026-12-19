# Firmware development

## Report paths

| Path | Modules |
| --- | --- |
| Controller → radio | [UART input](controller/main_mcu.c) updates [report caches](controller/reports.c). [Frame preparation](controller/link.c) gives queued commands priority over EE and EF reports. |
| Radio → USB | The [receiver ISR](dongle/radio.c) alternates two DMA slots. [Routing](dongle/route.c) splits EE into XInput on EP1 and desktop HID on EP2. EF goes to EP3. |
| USB → radio | [USB output](dongle/output.c) submits timed commands to the [scheduler](dongle/scheduler.c). [Frame parsing](dongle/parse.c) stages each reply before transmission. |

The controller builds each frame in the other TX slot and publishes its
address only if the radio is still idle and UART input has not changed.
[Interrupt tests](tests/test_tx.py) check both slot orders and first publication.

The receiver scheduler keeps four timed requests. It favors fewer attempts, then the
oldest request. The attempt budget is 30, 15, 7 or 4 with one to four active
slots. A lower budget can rise when a slot expires. Each request expires after
30 ms or retires at 30 attempts. A slot token distinguishes successive requests
when an ACK arrives after reuse.

## Build and tests

- `make TARGET=dongle inspect` writes disassembly and symbols. Select
  `TARGET=controller` for the radio. Use a fresh `OUT` when changing toolchains.
- The SDK ABI uses `-fpack-struct`. Only DMA buffers require explicit word
  alignment here. The [image checks](tests/test_image.py) also reserve space
  before the pairing and settings sectors and require over 600 bytes above BSS.
  Actual stack usage still needs measurement.
- The image links the SDK 3.6.1 driver library as shipped. Its wakeup routine no
  longer checks the OTP word that the F5 build of SDK 1.6.0 had to relax, so the
  project carries no power management code of its own.
- The startup code is built with `DP_THROUGH_SWIRE_DIS=0`. The SDK default turns
  off programming through USB D+ on every boot.
- `make check-controller` and `make check-dongle` run clean builds and
  [emulator tests](tests/tc32.py), including [OTA on simulated flash](tests/test_update.py).
  `make check-both` also [exchanges frames](tests/test_link.py) between the two
  builds. The emulator cannot verify interrupt timing, RF behavior or recovery
  from a failed update on hardware.

## Known behavior inherited from the factory builds

- A busy [EP3](dongle/input.c) keeps queued replies and clears the pending EF
  report. A busy EP2 leaves desktop changes pending.
- [Vendor replies](common/update.c) normally send 64 bytes on EP4. After a
  busy endpoint the retry sends only bytes 2–6.
- [Receiver rumble](dongle/feedback.c) queues AA/AA and BB/BB separately.
  The [wired controller](controller/host.c) repeats both continuously.
