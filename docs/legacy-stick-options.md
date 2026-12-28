# Restoring the 7.1.5.4 stick controls

The original Main-side hardware-option selectors are distinct from the
underlying algorithms. This note records their independently verified behavior
before making any change to the newer firmware.

## Evidence from the original 7.1.5.4 Main and SS4

The original 114188-byte Main image (SHA-256
`3b81a4ad188da14afd97384dae24f5bbd1e1434468a850ec5555eaf1fa3c637d`,
load address 0x08005000) has a dispatch table for commands 0x10–0x1f at
0x20000204. Its 0x13 handler is at 0x0800b804. The read function for 0x03
is at 0x0800b588. Running those original instructions against emulator RAM
gives the following independent selectors:

| Main 0x13 selector | Global address | Main 0x03 response byte 6 | Meaning |
|---|---|---|---|
| 5 | 0x2000096c | bit 4 | joystick debounce |
| 6 | 0x20000966 | bit 5 | joystick auto calibration |
| 7 | 0x2000096b | bit 6 | joystick rebound |
| 3 | no write | bit 2 unsupported | motion debounce (no-op on this model) |

The boot code normalizes erased debounce, auto-center and rebound settings to
one (0x080058cc–0x08005902), likewise the factory reset sets them to one.
The three settings are independently writable in the original firmware.

The archived SS4 4.2.2.3 UI and service SDK independently identify the relevant
three fields. `EnableJoystickDebounceCommandNewXInput` and
`EnableJoystickReboundCommandNewXInput` use command 0x13 selectors 5 and 7.
`ReadHardwareFunctionEnableStatusCommandNewXInput::ParseAckData` consumes
the corresponding capability bits at response byte 5 and state bits at byte
6. The UI can send a separate auto-center change when debounce changes.
Motion debounce uses selector 3, not 5 or 7, and is not implemented here.

The original 7.1 Main input routine at 0x08007f66 calls the rebound stage
0x080067b4 only when byte +279 equals one, and the debounce wrapper
0x0800774a only when byte +280 equals one. They do not have the same numerical
transfer functions as 7.2:

* 7.1 rebound operates on raw ADC-derived counts, before scale and center
  handling, and uses derivative detection and a 95% previous + 5% current
  blend while gated. For an original-function emulator trace held at raw
  17000, then released to 14000, 12000, 11000, the output is respectively
  16850, 16607, 16326. The 7.2 post-calibration gate attenuates the swing near
  center instead.
* 7.1 debounce wrapper calls 0x080069b4, 0x08006c10 and 0x08006e50, with
  mode-dependent adaptive raw movement thresholds, an accumulated mean, and
  an additional trigger path. Example original-function trace in a modeled
  mode byte 0x11: a stable raw value of 12000 remains 12000 during repeated
  increments to 12001 and 12010, then the third sample at 12060 passes 12060.
  The 7.2 stick-specific 24-count hysteresis operates after scaling.
* Therefore the old filter mathematics cannot be inferred merely from the
  SS4 UI or replaced by an exact-equivalence claim about the 7.2 pipeline.
  Moving the old algorithms into 7.2 would also require demonstrating the raw
  sampling, scale, auto-center, trigger interdependencies and calibration
  equivalence on hardware. That change is not attempted here.

The optional local oracle `main/tools/check-legacy-stick-flags.py` reproduces
the original Main-side selector/readback evidence and the two numerical
traces, from a user-supplied original image. It neither distributes the
original firmware nor accesses a physical controller.
