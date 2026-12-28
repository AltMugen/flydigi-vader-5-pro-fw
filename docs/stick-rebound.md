# Optional global stick rebound compensation (RBCF v1)

The independent rebound compensation filter attenuates the swing past center
when a stick is rapidly released, then gradually restores the normal output.
Disabling it passes the calibrated axis through without that attenuation. The
detector continues to process the real calibrated axes and retain its current
gate/ramp history, so re-enabling does not resume a stale state. This does not
change the other independently configurable [jitter filter](stick-debounce.md)
(DBCF kind 13), auto-center, calibration, mapping or polling rate.

Use the same qualified GPA6 A3 digest + one full-page read and A4 full upload as
DBCF, with private **kind 14** and eight bytes:

| Offset | Value |
|---|---|
| 0–3 | ASCII `RBCF` |
| 4 | version 1 |
| 5 | effective rebound filter: 0 off, 1 on |
| 6 | read-only status: 0 settled, 1 queued, 2 save failed/unavailable |
| 7 | reserved zero |

Write exactly eight bytes, with desired byte 5 and bytes 6–7 zero, and correct
CRC32. Unsupported, invalid, sparse, stale and pending writes are refused.
Successful A4 commit only queues the request; poll A3 and verify settled state
before claiming success. No A7 or blind retries. The setting is global,
independent of DBCF and slot HCFG. It has its own `f5.rbcf` storage key with
CRC32, exact verified readback, enabled fallback on absent or invalid records,
and prior live value retained on persistence failures. Global reset restores
enabled and invalidates pending writes; slot reset leaves it unchanged.

Support must be established through exact schema probing, not version alone.
This is a new fork capability, not a vendor Space Station setting. Emulator
and native tests cover protocol refusal, fault handling and release/overshoot;
physical calibration, reboot persistence and gameplay remain to be tested.
