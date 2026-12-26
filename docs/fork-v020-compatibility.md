# AltMugen v0.2.0 candidate compatibility

Local candidate based on Savely d4e65399 (master after v0.2.0). No physical validation is implied.

The published Preview4 app contract stays unchanged. `HCFG` version1 is an 8-byte record (`HCFG`,1,source,0,0), CURRENT_HAPTIC_CONFIG=12, GPA6 A3 page/digest and guarded complete A4 commit. The successful A4 response follows synchronous named EasyFlash write and exact readback. This is intentionally not an asynchronous v2 storage protocol; the existing GUI needs no wire change. Four profiles use the original `f5.hcfg.N` records including original CRC32. Missing record selects Auto (0); malformed or unavailable record selects Off (3). Game only (1) and Grip-linked (2) remain unchanged. No format alteration to HAPT/XMUL, and HCFG Off suppresses the trigger PWM/sample paths, not grip motors. Never interpret successful commit as merely queued persistence.

Unlike upstream's zero-level heuristic, Auto means exact four-byte V2 command is independent on both trigger channels, even if both are zero. BA explicitly selects legacy grip rumble; Grip-linked explicitly selects per-side mirror and follows the original fork's side-independent threshold/duty semantics (no fallback from opposite motor). Preserve V2 2250ms lost-stop timeout and source selection while levels are zero to protect mapped zero. Reuse upstream's direct duty transfer and 30ms start boost. The custom branch deliberately differs from the vendor reference here.

Only exact zero-length, zero padded, checksummed read-only protocol versions (07) and get control (10) frames are exempted from the normal minimum length check. The original Preview4 compatibility fix leaves write validation intact. This is not a general-length bypass.
