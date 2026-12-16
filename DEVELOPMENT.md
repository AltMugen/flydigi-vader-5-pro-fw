# Firmware development

## Report paths

| Path | Modules |
| --- | --- |
| Controller → radio | [UART input](controller/input.c) updates [report caches](controller/cache.c). [Frame preparation](controller/link.c) gives queued commands priority over EE and EF reports. |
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
- [Power management](driver/pm.c) replaces `pm.o` in a local copy of the SDK
  archive. Only this module uses `-fno-inline`. The SDK also calls `clock_time`
  and `irq_disable` out of line. [Tests](tests/test_pm.py) check the shared
  helpers, RAM code placement, retention defaults and cold boot with simulated OTP.
- `make check-controller` and `make check-dongle` run clean builds and
  [emulator tests](tests/tc32.py), including [OTA on simulated flash](tests/test_update.py).
  `make check-both` also [exchanges frames](tests/test_link.py) between the two
  builds. The emulator cannot verify interrupt timing, RF behavior or recovery
  from a failed update on hardware.

## Known behavior inherited from the factory builds

- [Command queues](common/queue.c) index 12 slots with `i & 11`. Entries 4–7
  overwrite 0–3. A full queue can still report success.
- A busy [EP3](dongle/input.c) keeps queued replies and clears the pending EF
  report. A busy EP2 leaves desktop changes pending.
- [Vendor replies](common/update.c) normally send 64 bytes on EP4. After a
  busy endpoint the retry sends only bytes 2–6.
- [Receiver rumble](dongle/rumble.c) queues AA/AA and BB/BB separately.
  The [wired controller](controller/host.c) repeats both continuously.
