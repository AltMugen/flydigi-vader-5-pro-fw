# Hardware checklist

What to try by hand on a controller and a receiver before an image counts as
tried. The tests run in an emulator that has no clock, no radio and no
peripherals; [testing](testing.md#what-the-tests-do-not-cover) lists what that
leaves out, and this list is for those things.

Go through all of it for every checkpoint image: the one image built from a
clean tree after a batch of changes. A row that cannot be tried, for want of a
dock or a Switch for example, is noted as not run, not as passed. Write each
run into the [log](#log).

The expected behaviour comes from the code. Where a row says "as the factory
image", the code does not settle what should be seen: try the factory image
once, write down what it does and compare with that.

## Before you start

1. Note the commit, the size and the SHA-256 of the image. The checkpoint
   image of Main is kept as `out/main-<commit>.bin`. The tests have to be
   green for that commit.
2. Read [Flashing](flashing.md). An image that starts but cannot run its USB
   update can only be replaced with a programmer, and nobody has tried that
   recovery.
3. Have the way back ready before you write anything: the three
   [factory images](flashing.md#factory-images), checked against their
   SHA-256, and the last image that worked. Keep a copy of Main's boot code and
   settings as well, made with the flasher's `dump`; no update file contains
   them. See [recovery](flashing.md#recovery).
4. Save your profiles in Flydigi's software. P10 deletes them.
5. Close Steam, games, Flydigi's software and browser tabs that use the
   controller before you flash or measure.
6. Have at hand a data cable, the receiver, a Bluetooth host, a Switch, the
   charging dock, and a program that shows sticks, triggers and buttons and can
   drive the rumble.

Start with the [updates](#updates), since they put the image on the
controller. If one of them fails, stop there and do not write another image
until you know why.

## Updates

The flasher's [README](https://github.com/savely-krasovsky/flydigi-vader-5-pro-flasher#readme)
has its commands. Run each write with `--dry-run` first. When both processors
of the controller change, start with the radio chip.

Do not change settings or profiles during an update, and wait 45 s after the last
change before you start one, so that it has reached the flash. A write of the
settings makes the USB loader wait, see
[architecture](architecture.md#interrupts-and-shared-state), and no update has
been tried during one.

### Main

A running image installs the next one, so the second write below is the first
that tests the loader of the image under test.

| # | Do | It failed if |
| --- | --- | --- |
| F1 | Write the checkpoint image over the one that is installed | The flasher reports an error, or the controller does not come back by itself |
| F2 | Write the same image again. Main is written every time | As F1. This is the loader of the new image |
| F3 | Write the factory image 7.2.2.8, then use the controller for a minute | As F1, or settings, profiles or calibration are gone |
| F4 | Write the checkpoint image again and go on with it | As F1 or F3 |
| F5 | Hold LB + Start + D-pad right for 3 s with the cable in, and write nothing | The PC does not see the device `0483:5720`, or the controller does not restart by itself after two minutes |

### Controller radio and receiver

These chips write the slot that is not running, so consecutive writes go to
alternate slots. The flasher skips an image whose CRC is already installed.
Three different images in this order put the new one into both slots: the
checkpoint image, the factory one, an older build of this firmware, the
checkpoint image again. Skip the table for a chip whose image has the same CRC
as at the last checkpoint, and say so in the log.

| # | Do | It failed if |
| --- | --- | --- |
| F6 | Radio chip: write the four images in that order, over the cable | A write ends with an error, the CRC that the flasher's `inspect` shows is not that of the image, or the pairing is lost |
| F7 | Receiver: the same, with the controller awake and paired | As F6 |
| F8 | Hold LB + Start + D-pad down for 3 s with the cable in, and write nothing | The controller has not restarted by itself after two minutes at the latest |

Do not break off an update to see what happens. A failed update has never been
tried on hardware, and this list is not the place to begin.

## Connection

The switch on the back has three positions. After it is moved the controller
goes dark and restarts. If it stays dark, press Home.

| # | Do | It failed if |
| --- | --- | --- |
| C1 | Dongle position, cable in | The PC does not see a gamepad, or input or rumble is missing |
| C2 | Dongle position, receiver in, no cable | No long pulse when the link comes up, or input or rumble is missing |
| C3 | Dongle position: plug the cable in and pull it out while playing over the receiver, five times | Input does not move to the cable or back to the receiver, a button or a stick stays stuck, or the controller has to be restarted |
| C4 | Pull the receiver out while the controller rumbles, wait 10 s and put it back | The rumble goes on, or the link does not come back |
| C5 | Bluetooth position: pair with a PC or a phone. It pairs as an Xbox Wireless Controller | It is not found, does not pair, or input or rumble is missing |
| C6 | Restart the controller and the host in turn | It does not connect again without pairing |
| C7 | Bluetooth position: plug the cable in while playing, then pull it out | Input does not move to the cable, does not return to Bluetooth afterwards, or the controller goes off. Going off came up only in some tries, so plug it in ten times |
| C8 | Bluetooth position, no cable: hold Menu + D-pad up for 3 s for Flashplay, then Menu + D-pad right for 3 s to go back | The mode does not change, or it is another one after a restart. Flashplay has neither the profile's mapping nor rumble |
| C9 | NS position: pair with a Switch | It does not pair, input or rumble is missing, or A and B or X and Y are swapped against their places on a Switch controller |
| C10 | Move the switch through all three positions and back, twice | The controller comes up in a mode that is not that of the switch, or does not start with Home |
| C11 | Hold Menu + Home for 3 s in the Bluetooth position and pair again | The old pairing still works, or a new one does not |
| C12 | The same in the dongle position, with the receiver close by and the controller rumbling | It does not pair with the receiver again, or the grip motors run on for more than a moment. By the code a rumble level lasts 100 passes, about 0.1 s, without a new request, but a trigger mode that the host has set stays. Write down what you see: nobody has looked |

## Input and calibration

Try I1 to I6 over the cable and again over the receiver.

| # | Do | It failed if |
| --- | --- | --- |
| I1 | Press every button: D-pad, A, B, X, Y, LB, RB, both stick clicks, Select, Start, Home, and C, Z and M1 to M6 as the profile binds them | One is missing, doubled, or stays pressed |
| I2 | Turn both sticks slowly around the edge | The circle has a gap or a corner, or does not reach full travel |
| I3 | Push each stick to the edge and let it snap back, in four directions | The report shows a push the other way, or does not settle in the center |
| I4 | Leave the controller alone for a minute | A stick or the gyro drifts |
| I5 | Pull each trigger slowly, with the stop at the short and at the long travel | At the long travel the value jumps or does not reach the end. At the short one it is not full at the stop, or not zero after the release |
| I6 | Hold a stick still and pull the trigger of the same side | The stick moves in the report |
| I7 | With a profile that maps the gyro, to a stick and to the mouse: tilt and turn | The direction is wrong, it jumps, or it goes on after the controller is still |
| I8 | Hold Select + Start + D-pad up for 3 s, turn both sticks around the edge, pull both triggers all the way, tap the same buttons briefly | No pulse and no calibration display at the start and the end, or I2 to I5 are worse than before |
| I9 | Restart the controller | The calibration of I8 is gone |
| I10 | Start a calibration and do nothing | It does not end by itself after a minute, or the old calibration is not back |

## Profiles

Quick switching and mapping on the controller are settings and are off by
default; turn both on in Flydigi's software for P5 to P7. A changed mapping
is written to flash about 10 s after the last edit, so wait 15 s before a
restart. The mapping runs in every mode but Flashplay; try P1 to P4
over the cable or the receiver, and P1 over Bluetooth as well.

| # | Do | It failed if |
| --- | --- | --- |
| P1 | Write a profile that binds a button to another one, a turbo, and two actions on one button by a tap and a long press | The profile is refused, or one of them does something else |
| P2 | Add a macro of several steps with pauses. Start it, and start it again while it runs | Steps are missing or out of order, or a button stays pressed at the end |
| P2a | Give the right trigger a curve that starts above zero, and bind a macro that plays once. Tap its button, wait until the macro has ended, pull the trigger and let it go. Start the macro again | The trigger does not go back to zero, or the macro plays differently the second time. The factory image keeps the trigger pressed |
| P3 | Add zones to a trigger and to a stick, and move through all of them in both directions | A zone does not fire, fires twice, or stays on outside it |
| P4 | Add a second layer, held and switched. Change layers with a button of the first one held down | The button stays pressed, or the wrong layer is active |
| P5 | Tap Menu + A, B, X and Y for the four profiles, also while a trigger is held | No short pulse, the wrong mapping, lights or vibration, or the trigger reads pressed after it is let go |
| P6 | Hold Mode, M1 and A for 1.5 s, then use M1. Hold Mode and M1 alone for 1.5 s to undo it | No two pulses, or M1 is not A and then itself again |
| P7 | Tap Mode + A twice, a second apart | Not one pulse and turbo on A, then two pulses and no turbo |
| P8 | Write a profile, wait 15 s, restart | The profile or the selected slot is not the one from before |
| P9 | Read, write and save each profile from Flydigi's software, over the cable and over the receiver | An error, a transfer that does not end, or a profile that reads back differently |
| P10 | Last of all, hold Select + Start + Menu for 5 s | Profiles and settings are not back at their defaults, a pairing in the Bluetooth or NS position is kept, or the stick calibration is lost |

## Vibration

| # | Do | It failed if |
| --- | --- | --- |
| V1 | Drive the left and the right grip motor alone and together, at a low and at a high level, in C1, C2, C5 and C9 | The wrong motor runs, a level cannot be told from the other, or the motor stutters |
| V2 | Stop the rumble from the host, and close the program while it rumbles | A motor goes on |
| V3 | A game with constant rumble for ten minutes | Input lags, or the controller restarts |
| V4 | Trigger vibration in the profile: off, and each kind the software offers, on both triggers | The wrong side or nothing plays, it goes on with the trigger released, or the trigger's value is stuck |
| V5 | Change the grip level in the software, wait 40 s, restart | The rumble is not weaker or stronger, or the level is not kept |

## Lights, display and dock

| # | Do | It failed if |
| --- | --- | --- |
| L1 | Set each lighting mode the software offers, with another color and brightness. Wait 15 s, restart | It is not shown, or is not back after the restart |
| L2 | Look at what the controller shows in C1, C2, C5, C8 and C9, while it searches and when it is connected | It shows another connection or state than the one it is in, or freezes |
| L3 | Compare the battery level with the one the software shows, off the cable and on it | They differ, or charging is not shown |
| L4 | Put the running controller on the dock, take it off, put it on switched off | The lights, the display or the power state are not as the factory image. Off the dock the profile's lights do not come back within a few seconds |
| L5 | Change the dock's lights while the controller shows them | The controller does not follow |

## Power

Without the cable, except where it says otherwise. The controller sleeps after
15 minutes by default; set 1 minute in Flydigi's software for W3. Only a button
or a stick pushed most of the way counts as use, moving the controller does
not.

| # | Do | It failed if |
| --- | --- | --- |
| W1 | Hold Home until it pulses, after 5 s, and let go. Press Home. Over the receiver and over Bluetooth | It does not go off, comes back by itself, or does not start |
| W2 | Hold LB + RB + Start for 3 s. Have the cable at hand. This is not the way to switch off: it is the request behind [Q8](#open-questions) | What it does is not as the factory image, or it has not restarted by itself after two minutes at the latest |
| W3 | Leave it connected and untouched, over the receiver and over Bluetooth | It does not sleep after the time that is set, or Home does not wake it and connect it again |
| W4 | Use it for longer than that time | It sleeps while in use |
| W5 | Leave it on in the dongle position with no receiver | It does not sleep after a minute |
| W6 | Switch Bluetooth off on the host. The same with the Switch asleep | It does not go off within a few seconds |
| W7 | On the cable in the dongle position, leave it untouched for longer than the time that is set | It sleeps |
| W8 | Plug the cable in while it is off, press Home, switch it off again, pull the cable out | It does not show that it charges, does not start, or does not stay off |
| W9 | Let it sleep overnight | It does not wake, or the battery level has clearly dropped. Write down both levels |
| W10 | Play until the battery is empty, then charge it | It restarts over and over instead of going off by itself some seconds after the last bar is gone, or does not charge or start afterwards |

## Time of a pass

Main's loop has to get through each pass within 1 ms, and no test can say
whether it does. An image built with `PASS_TIMING=1` keeps the time of the
passes by state, and what each step of them takes; see
[pass_timing.h](../main/system/pass_timing.h). It is not for release, and has to
pass its tests like any other:

```sh
make -j4 check-main PASS_TIMING=1 OUT=out/timing
```

A separate `OUT` is needed, since make does not rebuild for a changed setting.
Write `out/timing/main/main.bin` as in F1. [pass_timing.py](../main/tools/pass_timing.py)
reads the numbers through the cable or the receiver and needs `pip install
hidapi`:

```sh
python main/tools/pass_timing.py --clear   # print, then count afresh
python main/tools/pass_timing.py           # print
```

It prints one row for each state that had passes: how many, the mean and the
worst in microseconds, `late` for the passes that took 1 ms or longer, and
`headroom us` for what the worst one left. Below that comes a table for each of
these states with the mean, the share and the worst case of nine steps: the
display board, the sensors, input, mapping, haptics, reports, the dock, the
lights and the rest. The means of the steps add up to that of the pass; their
worst cases need not come from the same pass. The steps need an image from
`4b2df89` or later. With an older one the script says that the image does not
time them.

Connect one of the two at a time, since the script takes the first it finds. In
each run below use both sticks, both triggers, the buttons and the rumble for
two minutes. Do not change settings or profiles meanwhile: a write to flash
makes the worst pass much longer.

| # | Do | Row and table of steps to keep |
| --- | --- | --- |
| T1 | Cable, dongle position: `--clear`, play, read | `run (cable)` |
| T2 | Receiver, no cable: `--clear` once it is connected, play, read | `run wireless (dongle)` |
| T3 | Bluetooth position, already paired: restart, play, then plug the cable in without moving the switch and read. Do it twice, playing for two minutes and for ten | `companion (Bluetooth, NS)` |

The numbers are lost at every restart and cannot be read over Bluetooth. The
pass in which the connection changes can take seconds, which is why T2 clears
them after it, and why T3 ignores the cable's row. T3 cannot leave out the time
in which Bluetooth connects, so its `worst us` says nothing about playing. That
is what the two lengths are for: passes that are late only while it connects
come to about the same `late` in both runs, and passes that are late while you
play come to about five times as many in the longer one.

T1 and T2 failed if `late` is not 0 or `worst us` reaches 1000, T3 if `late`
grows with the length of the run, and each of them if the script reports that
this is not a timing image. Write down the load, that is what was moved and
whether it rumbled, and the line `Counting in ...`. The MH2113 has the cycle
counter, so that says core cycles, 144 to a microsecond. Go back to the
checkpoint image afterwards.

| Date | Commit | Run | Passes | Mean µs | Worst µs | Late | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 2026-12-22 | `74703fe` | T1, cable | 45477 | 814.5 | 944.7 | 0 | Load not recorded |
| 2026-12-22 | `74703fe` | T2, receiver | 18708 | 877.9 | 965.3 | 0 | Load not recorded |
| 2026-12-22 | `74703fe` | T3, Bluetooth | 1450 | 1100.6 | 31653.4 | 1039 | Load not recorded. A short run that includes the connecting, so it does not say how long a pass takes while playing |
| 2026-12-22 | `7cbfe26` | T1, cable | 21604 | 927.0 | 835532 | 4 | Not cleared after connecting: holds pauses of 835 and 37 ms. Load not recorded |
| 2026-12-22 | `7cbfe26` with more code in SRAM, see [ram_code.h](../main/base/ram_code.h) | T1, cable | 33457 | 358.0 | 835067 | 4 | As the row above |

All of them are from one controller. The rows of `74703fe` were counted in core
cycles, the first of `7cbfe26` in microseconds; why the counter was not used then
is not known. For the last row the line `Counting in ...` was not written down.

## Power consumption

Measure the current from the battery with the same instrument, the same battery
charge and the same profile for both firmwares, and write the instrument down.
Without one, leave the table as it is: not measured is an answer, an estimate is
not.

| State | Factory images | This firmware |
| --- | --- | --- |
| Off, no cable | not measured | not measured |
| Connected over the receiver, untouched | not measured | not measured |
| Playing over the receiver, no rumble | not measured | not measured |
| Playing over the receiver, constant rumble | not measured | not measured |
| Connected over Bluetooth, untouched | not measured | not measured |
| Playing over Bluetooth, no rumble | not measured | not measured |

## Open questions

Not part of a checkpoint. These are measurements that would settle what the
[protocol notes](protocol.md#not-understood-yet) list for Main. None has been
made. Q1 to Q4 need the controller open. The pins are named in
[board_pins.h](../main/driver/board_pins.h), and what is expected comes from the
code.

| # | Measure | What it settles |
| --- | --- | --- |
| Q1 | With no power at all, battery included, the continuity between PB7 of Main and PB0 of the radio chip | Whether PB7 wakes the radio chip, as its levels suggest, and does not switch the USB cable |
| Q2 | The voltage on PC14, PA14, PB7, PC15, PB2 and PA13 over the receiver, on the cable, over Bluetooth, in the NS position, in Flashplay, in the update modes of Main and of the radio chip, charging while off, and asleep. Note the USB IDs the PC sees on the cable each time | What the pins switch. Expected on PC14 and PA14: both low in the dongle position, in Flashplay and in the radio chip's update, both high in Main's update, and only PA14 high over Bluetooth and in the NS position |
| Q3 | Which chips lose their supply or their enable input when PC15, PB2 and PA13 go low | What the three outputs are for. PC15 may enable the motor drivers |
| Q4 | The marking of the motion sensor, expected to be `7I22` | Whether it is the SC7I22 its registers point to |
| Q5 | The length of the acceleration vector in the reports, with the controller at rest | The range of the accelerometer: about 4096 is 4 g, about 2048 is 8 g |
| Q6 | Snapshot `1B` of Main ([snapshot.c](../main/protocol/snapshot.c)), its bytes `power`, `link` and `pairing_code`, wherever a host can read it: on a charger, a PC, a sleeping PC and the dock, while Bluetooth pairs and after the host is lost. No tool here prints it | When the display board reports cable state 1, and link state 3 in the low bits of `pairing_code` |
| Q7 | A USB capture of Flydigi's software with this controller | Whether it sends command `D0`, and what it puts into the third and fourth byte of `12` |
| Q8 | Last of all, on the cable: LB + RB + Start for 3 s, or command `1F` with 2. Write down which USB device appears. The controller may not answer until it restarts, after two minutes at the latest | Whether this is an update mode of the display board, as its sequence looks, and not a power off |
| Q9 | The current in standby in each position of the switch, with PB13 and PB14 pulled down as now and with an image that leaves their pull-ups | Why the pull-ups are turned over before standby |

## Log

One line for each run, newest first. Name the commit and the first digits of
the SHA-256 of every image that was installed. List rows by number: the ones
that failed with what was seen, and the ones that were not run with the reason.
A run with nothing failed also goes into the
[status](../README.md#status).

| Date | Images | Who | Failed | Not run |
| --- | --- | --- | --- | --- |
| 2026-12-22 | Main `f8ea6fc`, `c633e8a1` | The owner | Nothing. Only C7 and W6 were tried, and both passed. With an image before `f8ea6fc` the controller had once gone off when the cable was plugged in in the Bluetooth position | Every other row: not tried yet |
| 2026-12-22 | Main `74703fe`, `c216fdd9` | The owner | Nothing. Only F1 and F2 were tried, and both passed. T1 to T3 ran on the timing image of the same commit, see [above](#time-of-a-pass) | Every other row: not tried yet |
