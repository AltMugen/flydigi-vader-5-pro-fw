# Wireless idle timer and third-party host polling

This local candidate addresses the reported "sleep timer enabled, controller
doesn't switch off." It changes Main only, no wire or persistent configuration
format, no bootloader, radio, receiver, SI or app changes. Hardware validation
is still required before publication.

## Evidence

- The exact factory 7.2.2.8 reconstruction (`main-reconstruction-v1`;
  `main/protocol/controller.c`) resets the inactivity timer before every
  frame removed from the receive queue. The v0.2.0 refactor did the same.
- SDL's Flydigi HIDAPI driver renews its output control lease and queries
  device information every 30,000 ms; more recent versions query status too.
  Those requests keep the timer from ever reaching zero even when nobody
  touches the controller. In the corresponding SS5 WebHID code,
  `router-BRaNXUde.js` starts a 30,000 ms interval for takeover status when
  third-party access is allowed and the controller is connected;
  `vendor-gpa6-core-BPfCX4IE.js` sends empty command 0x10. The GUI source
  is saved under the project's previous official-trigger audit.
- Vader5 Control's normal `readDevice` is an explicit, one-shot operation;
  its basic information/access status commands 0x01 and 0x10 are read-only,
  and its native input tester uses SDL. Profile reads/digests, configuration
  writes and other real operations must retain their normal idle renewal.
- Factory and new Main were both run in the emulator with the actual UART
  receive/dispatch path and the actual second-based inactivity code, with
  the serial reply sink and physical board/flash effects stubbed. With a
  one-minute timer, both request sleep on second 61 with no host packets.
  With steady 30-second heartbeat or read-only poll traffic, the factory
  never requests sleep during a 150-second simulated interval, whereas
  the candidate requests sleep on second 61. All claim replies remain
  positive; precisely those three differences are recorded in DV-78.

## Policy and limits

Only in wireless dongle mode (including its stored alias) ignore the idle
renewal for these **well-formed, consumed** requests:

- 0x01 device info, 0x07 protocol versions, and 0x10 control status with
  empty parsed payload (including the fork's guarded legacy short 07/10).
- 0x1C only when it is a successful renewal of the *currently held* lease
  with the same owner name, permission enabled, and a nonzero acquire flag.

Do not ignore the first acquisition, release, ownership change or denied
claim, actual haptics, explicit profile operations, settings, diagnostic
requests, malformed-but-queued frames, or other commands. The frame still
passes through the unmodified command handler, normal reply and lease-life
logic. Backpressure and checksum-rejection remain unchanged. No general
"ignore all polling" rule is being added; another periodic command outside
the narrow list can still keep the controller awake.

The existing physical input detection still resets the timer. While a claimed
wireless dongle controller is in actual use, additional conservative
keep-awake margins recognize held valid buttons, stick deflections exceeding
4096/32768, calibrated trigger travel (including a digital stop) above 16/255, or bias-corrected valid
gyro magnitudes above 128 counts. These thresholds guard sustained input
that the stock edge/large-stick detector does not count and should be
verified against physical sensor noise and games before release.

An active calibration, transfer, diagnostic stream, or pending settings
save/reset also renews the timer in wireless dongle mode; it starts a full
idle interval after completion or cancellation. The existing disabled
setting, unlinked timeout, service-stage protection, cable and standby
gates, battery/charging policy and Bluetooth/Switch paths are not changed.

## Bench checklist before release

1. Set idle to one minute and enable third-party control. With the receiver
   attached and controller connected, repeat at rest: Steam normal client
   fully closed, Steam native active, factory SS5 open, and our app idle /
   native tester active. Count the interval from the last real input.
2. Repeat while holding a trigger/button, maintaining a modest stick
   deflection, playing a gyro-only input pattern, and playing a title with
   independent rumble. Controller must not sleep during activity. Leave
   neutral afterwards and confirm idle sleep.
3. Exercise canceled and completed calibration, transfer, configuration
   reads/writes; test sleep disabled, link lost/reconnected, USB cable,
   Bluetooth, controller actively charging and charging in standby.
4. Verify wake after a real sleep; repeat receiver-first startup, check
   Steam still sees the native controller and retains ownership. Capture
   actual request opcodes if the timer is still blocked (zero rumble
   refreshes, other diagnostic/status commands and repeated refused
   acquisition are deliberately not exempt here).

Do not infer physical validation from the emulator results.
