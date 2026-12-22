# Architecture

## The devices

The Vader 5 Pro has three processors, and this project builds the firmware of
each. The main MCU, an MH2113 with a Cortex-M3 core, reads the sticks, buttons
and sensors, applies the profile and drives the motors. The two Telink B80
chips carry its reports to the PC.

```mermaid
flowchart LR
    main[Main MCU<br>main/] <-->|UART, 1.5 Mbit/s| radio[Radio chip<br>controller/]
    radio <-->|2.4 GHz| receiver[USB receiver<br>dongle/]
    receiver <-->|USB| pc[PC]
    radio <-.->|USB, with the cable in| pc
```

Everything that crosses these links is a 32-byte frame.
[Protocol notes](protocol.md) describe the frames, the radio packets and the
USB endpoints.

## Source tree

| Directory | Contents |
| --- | --- |
| `common/` | Code built into both Telink images: USB, the update, queues, channel hopping, radio timing, the test tone |
| `main/` | The main MCU inside the controller. Builds `main.bin`, see [its README](../main/README.md) |
| `controller/` | The radio chip inside the controller. Builds `F5-RF-dev.bin` |
| `dongle/` | The USB receiver. Builds `F5-Dongle-dev.bin` |
| `tests/` | Emulator tests that run the linked Telink images, see [testing](testing.md). Main's are in `main/tests/` |
| `tools/` | Setup scripts, the image packer and the `compile_commands.json` generator |

The code in `common/` is compiled once per image with `F5_CONTROLLER` or `F5_DONGLE`
defined. It reaches the image it is built into through `app.h`, which each of
the two directories provides.

### `common/`

| Module | Role |
| --- | --- |
| [protocol.h](../common/protocol.h) | Frame, packet and report layouts, with their sizes asserted |
| [control.c](../common/control.c), [usb.c](../common/usb.c), [usb_device.c](../common/usb_device.c) | USB setup packets, descriptors and endpoint setup |
| [usb_hid.c](../common/usb_hid.c), [desktop.c](../common/desktop.c) | Keyboard, mouse, consumer and system reports |
| [update.c](../common/update.c), [checksum.c](../common/checksum.c) | Vendor requests, the firmware update and its CRCs |
| [queue.c](../common/queue.c) | Fixed-size packet queues |
| [hopping.c](../common/hopping.c) | The channel list both peers step through |
| [radio_timing.c](../common/radio_timing.c), [radio_timing.h](../common/radio_timing.h) | Settle times, and names for radio registers the SDK header leaves unnamed |
| [axes.c](../common/axes.c) | Stick resolution masks |
| [test_mode.c](../common/test_mode.c), [tone.c](../common/tone.c) | The `F3` radio test mode |
| [diagnostics.h](../common/diagnostics.h) | Layouts of the `F8` to `FB` statistics reports |
| [storage.h](../common/storage.h), [identity.c](../common/identity.c) | Flash layout and the device ID |
| [boot.h](../common/boot.h), [platform.h](../common/platform.h) | Startup sequence, clock and `STATIC_ASSERT` |

### `controller/`

| Module | Role |
| --- | --- |
| [entry.c](../controller/entry.c) | Startup and pin setup |
| [cycle.c](../controller/cycle.c) | Main loop, link status reports to the main MCU, sleep |
| [irq.c](../controller/irq.c) | Interrupt dispatch |
| [main_mcu.c](../controller/main_mcu.c) | UART input from the main MCU and reports back to it |
| [reports.c](../controller/reports.c) | Caches of the latest `EE` and `EF` report |
| [link.c](../controller/link.c) | Pairing, the transmit cycle and replies from the receiver |
| [channels.c](../controller/channels.c) | Counting missed replies and negotiating channel changes |
| [radio.c](../controller/radio.c) | Radio setup, transmission and radio interrupts |
| [host.c](../controller/host.c) | Choice between USB and radio, and output reports from the USB host |
| [storage.c](../controller/storage.c), [settings.c](../controller/settings.c) | The paired receiver's ID and the settings record |
| [pins.h](../controller/pins.h) | Pin assignments |

### `dongle/`

| Module | Role |
| --- | --- |
| [entry.c](../dongle/entry.c) | Startup |
| [cycle.c](../dongle/cycle.c) | Main loop |
| [irq.c](../dongle/irq.c) | Interrupt dispatch |
| [radio.c](../dongle/radio.c) | Radio setup and the two receive slots |
| [parse.c](../dongle/parse.c) | Checking a received frame and building the reply |
| [route.c](../dongle/route.c) | Sorting the reports in a frame by destination |
| [input.c](../dongle/input.c) | Controller input on its way to the USB endpoints |
| [output.c](../dongle/output.c), [feedback.c](../dongle/feedback.c) | Host reports and motor commands on their way to the controller |
| [scheduler.c](../dongle/scheduler.c) | Which reply goes into the next radio frame |
| [link.c](../dongle/link.c), [channels.c](../dongle/channels.c) | Radio restarts, hopping and channel changes |
| [pairing.c](../dongle/pairing.c) | Identifying the controller during pairing |
| [status.c](../dongle/status.c) | USB attachment, link timers and report counters |

## Main

### Modules

The directories of `main/` are layers, and a lower one does not include a
higher one. [Its README](../main/README.md#layers) has the exact rules.

| Directory | Role |
| --- | --- |
| `base/` | Types and helpers every layer shares |
| `startup/` | Vectors, reset and fault handlers |
| `driver/` | Clocks, pins, ADC, DMA, the motion sensor, serial lines, motor PWM |
| `input/` | From raw samples to positions: calibration, stick shape, triggers, gyro, battery |
| `mapping/` | The profile at work: layers, activators, curves, macros, turbo, mouse and keyboard |
| `haptics/` | Motor channels, waveforms, trigger vibration |
| `lighting/` | The lighting record format and its presets |
| `storage/` | Records in flash by key, through EasyFlash |
| `usb/` | The loader that receives an update of Main |
| `profile/` | What the stored records hold, their defaults and their live copies |
| `display/` | The display board, its icons and lights, pairing |
| `protocol/` | Host commands, reports, subscriptions, the radio chip and the dock |
| `system/` | The state everyone reads: settings, live records, status, queues, requests |
| `control/` | What acts on it: startup, the scheduler, the state machine, power, sleep, the factory test |

### One pass

[main()](../main/control/main.c) brings up the board and the modules and then
runs [scheduler_step](../main/control/scheduler.c) forever. There is no operating
system: interrupts count time and move data, and the loop does everything else.
A pass does its work only when at least a millisecond has gone by since the
last one.

While the controller is in use, a sample goes this way:

```mermaid
flowchart LR
    adc[ADC, IMU, buttons<br>driver/] --> sample[controls_sample<br>input/]
    sample --> axes[axes_update, motion_update<br>input/]
    axes --> map[mapping_update<br>mapping/]
    map --> haptics[haptics_update<br>haptics/]
    haptics --> save[save_inputs<br>protocol/]
    save --> out[protocol_update or<br>companion_reports_update<br>protocol/]
```

Each state has a function in [scheduler.c](../main/control/scheduler.c) that
lists every call of its pass in order.

### States

[select_state](../main/control/state_select.c) works out the state from the
startup stage, the power state, the connection mode and the transport.
[transitions.c](../main/control/transitions.c) does what belongs to leaving one
state and entering the next.

| State | When |
| --- | --- |
| `STATE_BOOT` | Until the startup steps are done |
| `STATE_RUN` | On the cable in the dongle and Bluetooth modes |
| `STATE_RUN_WIRELESS` | On the receiver. Runs as `STATE_RUN` does |
| `STATE_COMPANION` | Bluetooth without the cable, and the NS position. The radio module builds the reports |
| `STATE_RAW` | Flashplay. As `STATE_COMPANION`, without mapping and haptics |
| `STATE_SLEEP` | Standby: the controller is off and only charges |
| `STATE_READY` | Never: nothing sets the power state that asks for it |
| `STATE_SEQUENCE` | A [service sequence](../main/control/service_sequence.h): an update of Main or the radio chip, or the one the code calls a power off, probably an update of the display board, see [stage.h](../main/system/stage.h) |
| `STATE_FACTORY` | The factory test |

### Code in SRAM

The factory image runs its per-sample input and mapping arithmetic and the
transport queues from SRAM, where instructions need no flash wait states. This
firmware marks that set `RAM_CODE` and adds the functions that a pass of the main
loop spends most of its time in, which made a pass on the cable 2.6 times shorter.
Read [ram_code.h](../main/base/ram_code.h) before adding a function to it or
taking one out: it has the measured times, and what has to stay in flash.

## Execution model of the Telink images

Each image is one main loop and one interrupt handler. There is no scheduler
and no heap. `main` sets up the clock, loads the settings, starts an 800 ms
watchdog and then calls the cycle function forever.

A 1 ms timer and the radio raise interrupts on both chips, the UART on the
controller as well. Interrupt code handles what cannot wait: taking a frame
from the radio, answering it, and reading the UART. The main loop does the
rest.

### Controller

[run_cycle](../controller/cycle.c) services the UART, USB and vendor
requests, decides between USB and radio, checks whether to sleep, runs the
active mode and reports link changes to the main MCU.

The controller is in one of three modes:

| Mode | When | What runs |
| --- | --- | --- |
| `MODE_RADIO` | `RADIO_SELECT_PIN` is high, or it is low and the USB bus is powered down | The transmit cycle towards the receiver |
| `MODE_USB` | The cable carries the reports | Input goes from the UART straight to the USB endpoints |
| `MODE_EMI` | The `F3` test mode | A continuous tone |

Leaving the USB path restarts the chip.

The main MCU holds `WAKE_PIN` high while the radio chip has to stay awake.
When it goes low the chip enters deep sleep, and a high level wakes it.

### Receiver

[receiver_cycle](../dongle/cycle.c) services USB and vendor requests, then the
link, the input towards the host, the radio and the repeats of motor commands.
The radio interrupt does the time-critical part: it hands the other receive
slot to the radio, parses the frame and starts the reply.

The controller sends about once a millisecond and the receiver answers in the
same slot. The receiver restarts its 1 ms timer on each valid frame, so its
tick stays aligned to the controller.

## Report paths

| Path | Modules |
| --- | --- |
| Controller → radio | [UART input](../controller/main_mcu.c) updates the [report caches](../controller/reports.c). [Frame preparation](../controller/link.c) gives queued commands priority over `EE` and `EF` reports. |
| Radio → USB | The [receiver interrupt](../dongle/radio.c) alternates two DMA slots. [Routing](../dongle/route.c) splits `EE` into XInput on EP1 and desktop HID on EP2. `EF` goes to EP3. |
| USB → radio | [USB output](../dongle/output.c) submits timed commands to the [scheduler](../dongle/scheduler.c). [Frame parsing](../dongle/parse.c) stages each reply before transmission. |

The controller builds each frame in the transmit slot the radio is not using
and publishes its address only if the radio is still idle and the UART input
has not changed. [Interrupt tests](../tests/test_tx.py) check both slot orders
and the first publication.

Reports to the main MCU are queued and leave one at a time with a pause
between them, which is what the main MCU frames on.

### Receiver scheduler

The scheduler keeps four timed requests. It favors the one with fewer
attempts, then the oldest. The attempt budget is 30, 15, 7 or 4 with one to
four active slots, and a lower budget can rise when a slot expires. A request
expires after 30 ms or retires at 30 attempts. A slot token tells successive
requests apart when an ACK arrives after the slot was reused.

## Rules that the hardware imposes

### Interrupts and shared state

State that both the interrupt handler and the main loop touch is read and
cleared with interrupts off. This covers radio frames, key and mouse reports
and the receiver's reply. State belongs to one module, which declares it in
its header.

Main has interrupts for the UARTs of the radio chip and the dock, USB and the
timers. Their priorities are in [irq.h](../main/driver/irq.h), under one
grouping of the priority bits that `irq_init()` sets before anything else:
the radio chip's UART, the timers and the USB wake-up pre-empt USB and the
dock's UART, and those two do not pre-empt each other.

The table lists everything in Main that an interrupt and the loop share, or
that DMA moves on its own. "Masked" is a short stretch between `irq_mask()` and
`irq_unmask()`, and a barrier is `irq_barrier()`, both in
[irq.h](../main/driver/irq.h).

| State | Writes | Reads | What keeps it whole |
| --- | --- | --- | --- |
| **1 kHz tick, `TIM6_IRQHandler`** | | | [timebase.c](../main/driver/timebase.c) |
| `timebase.ticks` | interrupt | loop | One word, read in one access |
| `timebase.elapsed` | interrupt counts, loop clears | both | The loop reads and clears it masked |
| `timebase.due[]` | interrupt raises, loop lowers | loop | The loop writes a flag only when it is up, and a tick that raises it again asks for nothing new |
| `timebase.phase` | interrupt | interrupt | Not shared |
| `callbacks[]` in [tick_timer.c](../main/driver/tick_timer.c) | loop, at startup | interrupt | Set before the timer runs, never changed |
| **Radio chip's UART, `USART3_IRQHandler`** | | | [link_uart.c](../main/driver/link_uart.c), [transport.c](../main/protocol/transport.c) |
| `link.rx` | DMA, interrupt clears | interrupt | Read when the line has gone idle |
| `link.tx` | loop | DMA | `uart3_write()` writes it while its channel is off |
| `link.on_receive` | loop, at startup | interrupt | One word, set once |
| `rx_queue`, `rx_buffer` | interrupt fills a slot and moves `write`, loop moves `read` | both | Each side has its own index. The interrupt fills only a free slot, and the loop frees a slot after it has copied the frame. `transport_init()` empties the queue masked |
| `transport.link_event`, `event_ready` | interrupt, loop clears the flag | loop | Read and cleared masked, since a newer report replaces one that was not taken |
| `transport.stats` | interrupt what arrives, loop what it sends and takes | loop | Each counter has one writer. Copied and cleared masked, so that they add up |
| `tx_queue`, `priority_queue`, `replied`, `last_reply` | loop | loop | Not shared. The frame that goes out is in `link.tx` |
| **Dock's UART, `USART1_IRQHandler`** | | | [dock_uart.c](../main/driver/dock_uart.c), [dock_serial.c](../main/protocol/dock_serial.c) |
| `dock_uart.rx` | DMA | interrupt | Read when the line has gone idle, before the channel starts again |
| `dock_uart.frame` | interrupt | interrupt | Not shared |
| `dock_uart.on_receive` | loop, at startup | interrupt | One word, set once `serial` is ready |
| `serial.frame`, `size`, `pending` | interrupt sets `pending`, loop clears it | loop | The interrupt fills the frame, then sets the flag, and drops what arrives while it is set. The loop clears it once it has handled the frame. Barriers keep the accesses to the frame on their side of the flag |
| `serial.stats` | interrupt what arrives, loop what it sends and handles | loop | Each counter has one writer. Copied masked |
| **USB, `USB_LP_CAN1_RX0_IRQHandler`** | | | [usb/](../main/usb) |
| All state of `control.c`, `device.c`, `features.c`, `power.c`, `reports.c`, `standard.c` and `transfer.c`, and the serial number in `descriptors.c` | interrupt; `usb_hardware_init()` before it connects the bus | interrupt | Not shared: the loop calls nothing in `usb/` after startup |
| The flash controller | interrupt for an update, loop for the settings | both | The loop holds the USB interrupt while the controller is unlocked, see below |
| **No interrupt** | | | |
| `samples` in [adc.c](../main/driver/adc.c) | DMA, without end | loop | One halfword per sample. A sum may mix two scans |

The other handlers share nothing. `USBWakeUp_IRQHandler` only clears its line,
the timers other than TIM6 are never started, and the fault handlers do not
return. No interrupt touches the motors: the loop alone plays the trigger
samples and counts them, in [motors.c](../main/driver/motors.c).

An update report erases or programs the flash inside the USB interrupt and
locks the controller when it is done. Inside a write of the settings that would
leave the loop with a locked controller, and the settings unwritten. So
[port.c](../main/storage/port.c) holds the USB interrupt, and only that one,
while the controller is unlocked: for one page to erase or one word to program,
never for a whole record. The controller is locked again before USB may come in,
and the report runs then. That holds USB for the erase of one page at most. On an
STM32F1 that takes 20 to 40 ms; it was not measured on this controller. The
factory image does not hold the interrupt.

For the host most of this is a slow answer. Going by ST's manual for the STM32F1,
a setup packet that arrives while an earlier packet still waits for the interrupt
gets no answer at all, so a host that gives up after a few tries can report a
transfer error. That can happen to an update that reads the slot back while the
loop erases a page of the settings, and the update can be repeated. A bus reset
waits as well: until it is served, the controller does not answer on its control
endpoint. Neither has been tested, in the emulator or on hardware.

Only USB code and `port.c` erase or program the flash. The ADC samples aside,
[test_preemption.py](../main/tests/test_preemption.py)
interrupts the loop's side of these exchanges at every instruction. A new
exchange gets a row here and a case there.

### Code in RAM

Flash code is slower than RAM code and cannot run at all while the flash is
being written. Functions marked `_attribute_ram_code_sec_` are copied to RAM
at startup; the interrupt handler and everything time-critical on the radio
path are among them.

Two things follow:

- A RAM function must not be `static`. The compiler may inline a static
  function into a flash caller, which silently moves it out of RAM.
- Interrupt code may call into flash only where
  [tests/test_ram_code.py](../tests/test_ram_code.py) lists the call. Both
  factory images already made those calls. Do not add to the list without a
  reason.

### Memory

Main links into the first 64 KiB of RAM at `0x20000000`.
[layout.ld](../main/layout.ld) places the SRAM code, data, BSS, a small heap, a
2 KiB stack and, above the stack, the profile buffers.

The B80 has 16 KiB of RAM at `0x840000`. It holds the RAM code, data, BSS and
the stack, which grows down from the top.
[tests/test_image.py](../tests/test_image.py) requires more than 600 bytes
above BSS. Actual stack usage has not been measured.

The SDK ABI uses `-fpack-struct`, so nothing is aligned unless asked. Buffers
that DMA reads or writes must be word-aligned and are declared with
`_attribute_aligned_(4)`; the same test checks each of them by name and size.

Layouts that cross a wire or sit in flash carry a `STATIC_ASSERT` on their
size and offsets.

### Flash

Main has 1 MiB at `0x08000000`:

| Address | Contents |
| --- | --- |
| `0x08000000` | Boot code. No update contains or replaces it |
| `0x08003000` | Activation record of the application slot |
| `0x08004000` | Activation record of the spare slot |
| `0x08005000` | The application, up to 236 KiB |
| `0x08040000` | Spare slot of 256 KiB, where an update puts the new image |
| `0x080E0000` | Settings, profiles and calibration, 128 KiB |

[regions.c](../main/usb/regions.c) holds the slots and
[ef_cfg.h](../main/storage/ef_cfg.h) the settings area.

Each Telink chip:

| Address | Contents |
| --- | --- |
| `0x00000` | Image slot 0, 64 KiB |
| `0x10000` | Image slot 1, 64 KiB |
| `0x1A000` | Controller only: append-only records of the paired receiver's ID |
| `0x1F000` | Settings record of 20 bytes. Its first word is the device ID |

The boot ROM starts the first slot whose header carries the marker `KNLT` at
byte 8. An [update](flashing.md) writes the other slot and then erases the
marker of the running one.

The two regions above `0x10000` sit inside slot 1, so an image must end below
them whichever slot it lands in: at most 40 KiB for the controller and 60 KiB
for the receiver. The update refuses a longer image, and the image test
checks the same limit at build time.

## Build decisions

- The images link the SDK 3.6.1 driver library as shipped, and the project
  carries no power management code of its own.
  [tests/check.py](../tests/check.py) checks the library's hash.
- The startup code is built with `DP_THROUGH_SWIRE_DIS=0`. The SDK default
  turns off programming through USB D+ on every boot, and these devices have
  no other debug pin. The image test fails if any code loads the address of
  that control register.
- Only this project's sources are held to `-Wall -Wextra -Werror`. SDK sources
  are built as they are, and SDK headers count as system headers.
- All three images report the factory versions: 7.2.2.8 for Main, 1.0.4.8 for
  the radio chip and 0.4.8.5 for the receiver.
