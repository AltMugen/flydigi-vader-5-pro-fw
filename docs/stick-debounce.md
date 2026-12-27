# Optional global stick debounce (DBCF v1)

## What the setting changes

In 7.2.2.8 the final `suppress_jitter()` stage of `process_sticks()` holds each
axis within a band of 24 signed axis counts (about 0.073% of one-sided travel).
`DBCF` disables only this stage after center tracking, scaling and rebound.
It does not bypass ADC smoothing, stick calibration, automatic center tracking,
rebound compensation, radius correction, trigger/magnet compensation or mapping
curves/report resolution. Full calibrated endpoints remain reachable; while the
filter is off its previous-axis state follows the current output so re-enable
cannot apply an old sample. Calibration path remains unchanged. This may expose
minor stick fluctuations, and cannot promise a lower polling interval or latency.

The archived SS4 UI's `joystickDebounceEnabled`/`joystickDebounceUsable` fields
were global and its ordinary UI disabled auto-calibration along with debounce
(and enabled debounce when enabling auto-calibration). It had separate rebound
controls and independent `Enabled1` handlers too. SS5's 7.2 global options lack
a debounce field. In the reconstructed 7.2.2.8 input pipeline, center tracking
uses the raw sample before hysteresis, so our control intentionally does not
alter the vendor's existing auto-center flag. This is a new fork capability,
not an assertion that SS4's old command/flag is safe for 7.2.2.8.

## Wire contract

The existing GPA6 A3 read / A4 **full** upload are reused, `CURRENT_STICK_CONFIG`
(kind 13). Exact identity qualification remains device type 130 / Main 7.2.2.8 /
features 0x27 / GPA6 formats 22,110,10. Version alone never identifies DBCF.
The host probes A3 digest, reads one full page and requires this exact schema:

| Offset | Value |
|---|---|
| 0–3 | ASCII `DBCF` |
| 4 | schema version 1 |
| 5 | effective filter: 0 off, 1 on |
| 6 | read-only status: 0 settled, 1 queued/pending, 2 save failed/unavailable |
| 7 | reserved zero |

Writes must contain byte 6 and 7 zero, byte 5 desired 0/1, exact magic/version
and all 8 bytes explicitly written. A4 BEGIN with total=8 and target CRC32;
WRITE offset 0 count 8; COMMIT total=8 and same CRC. Partial/sparse uploads,
splice/delta, invalid versions or values, CRC mismatch, aborted/stale generation
and writes while pending are rejected. A4 success acknowledges queuing, **not**
durability nor immediate effect. The settings task (`settings_update`) owns
one named save with exact readback, changing the live filter only after success;
A3 read status shows completion or failure. Poll read-only with a bounded timeout
and verify byte 5 and status 0. Do not retry A4 automatically or send A7. If exact
status is uncertain, read again. HCFG v1 remains unchanged. A3's slot byte is
current device context for scoping, but DBCF applies to all slots.

## Storage and compatibility

The independent named `f5.dbcf` EasyFlash record holds eight write-format bytes
plus little-endian CRC32 of all eight bytes. No change to vendor 80-byte global,
XMUL/HAPT, factory calibration or numbered keys. Missing means enabled; invalid
or unavailable read also falls back to enabled and exposes status 2. A verified
save updates runtime; failed/uncertain readback keeps prior runtime state.
Global reset clears pending and restores enabled without writing an absent key;
resetting an individual slot does not alter this shared setting. A firmware that
lacks DBCF does not expose the control. Never infer support from 7.2.2.8 alone.
Do not substitute a guessed vendor setting on SS4 or SS5.

## Validation and release boundary

Native pipeline tests demonstrate tiny deflections passing only when disabled,
full endpoints, current hysteresis history after re-enable, unmodified tracking
and calibration. ARM emulator exercises A3/A4, persistence, no write in protocol
handler, pending/failed state, exact readback, invalid/missing schema, global
reset cancellation, and no writes on bad input. Differential DV-79 records only
one exact intentional read-only difference to stock; default input/filter cases
stay unchanged. Tests do not measure real flash programming latency, actual
axis noise, report cadence, SS4/SS5 interoperability on hardware, or physical
reboot persistence. Physical verification must precede publication; no hardware
was flashed or modified here.
