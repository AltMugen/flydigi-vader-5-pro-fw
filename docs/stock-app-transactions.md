# Stock application record interoperability

The compatibility test uses actual Main ARM code in the command emulator, with
EasyFlash substituted by an in-memory table keyed by each actual flash name.
No device is connected. The vendor SS5 WebHID command shapes used here are: A0
per-field options, A2 slot selection, A3 16-byte pages and digests, A4 full and
splice uploads, A7 save, AF reset, and 53 haptic profile updates.

Ordinary single-client operations on the Preview4 ELF and on the v0.2.0 candidate
keep the same private HCFG v1 per-slot policies, custom RGB1 bank layout, and
standard mapping/lighting/global/haptic record formats. Standard lighting writes
intentionally take ownership of the LEDs without discarding the private RGB
configuration. Explicit resets can also select stock LED ownership; the private
RGB payload remains. Global reset preserves all HCFG slots; resetting an
individual profile clears that slot's HCFG. These behaviors are exercised using
real storage names, save queues and a fresh dynamic renderer reload. The SS4
legacy app uses a different transport/backend; this test does not establish that
SS4 can connect to Main 7.2.2.8 or replace SS5. Neither Windows nor a real gamepad
has been tested.

## Intentional divergence from the original profile transaction behavior

Original code cached A3 pages by kind and used the selected slot in each reply.
If another client or a local shortcut switched the selected profile, the later
page could contain bytes from the old profile advertised as the new one. A4
transactions similarly committed to whichever profile was then active. This
behavior is reproduced on Preview4 and unmodified 75a1acd, including a complete
wrong-slot lighting write to `dev_lit_1` and a mapping splice write.

The guard adds a live-profile generation that changes after a successful slot
load and during reset/load. A cached A3 continuation page from an earlier
generation returns a structured `REPLY_FAILED`, the current slot, original kind
and requested page, with no data; the host can start over at page zero or query
its digest. A4 mapping/lighting commits from a previous generation return a
nonzero status **and zero size/CRC** before touching records. The latter matters
because SS5 tolerates a nonzero commit status when the response's final digest
still matches the requested data. A fresh full/delta transaction works normally.
This does not change standard record schemas, backup format, or private HCFG
protocol. Firmware does not silently restart transactions.

These are slot-generation guards, not a multi-client lock: same-slot changes
can still race; the protocol has no client/transaction ID or explicit destination
slot in A4. A second client can overwrite the one A3 cache or start a new A4, and
an application may independently retry a refused delta as a new full upload.
The firmware cannot infer that new upload's original intended slot. Sequential
use of either application is recommended; do not edit the same controller with
two active writers. Hardware and browser/end-to-end verification remain needed.

Run `make check TARGET=main DYNAMIC_LIGHTING=1` for the focused
`main/tests/test_stock_app_compat.py` plus existing coverage. The base flavor
also runs the stale cases; only the private RGB interoperability scenario is
skipped when dynamic lighting is not compiled. Tests are intentionally expected
to fail the stale scenarios on the previous images.

In the combined AltMugen candidate only, the same stale pre-commit generation
refusal and zero digest also cover private HCFG v1 and DBCF v1 requests. Both
private clients track the echoed slot; their existing independent byte coverage
and generations remain enforced. HCFG v1 commits synchronously to the current
profile as before. DBCF's accepted commit remains global and queued: switching
slots *after* a successful commit cannot cancel persistence; a global reset
still cancels the queued write before settings service. The actual A2/AF and
settings-task emulator tests verify both directions, including returning to the
original slot before committing. No vendor record format, private schema or
multi-client/session-lock claims are introduced by this integration.
