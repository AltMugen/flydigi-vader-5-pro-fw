# AltMugen v0.2.0 candidate compatibility

Local candidate based on Savely d4e65399 (master after v0.2.0). No physical validation is implied.

The published Preview4 app contract stays unchanged. `HCFG` version1 is an 8-byte record (`HCFG`,1,source,0,0), CURRENT_HAPTIC_CONFIG=12, GPA6 A3 page/digest and guarded complete A4 commit. The successful A4 response follows synchronous named EasyFlash write and exact readback. This is intentionally not an asynchronous v2 storage protocol; the existing GUI needs no wire change. Four profiles use the original `f5.hcfg.N` records including original CRC32. Missing record selects Auto (0); malformed or unavailable record selects Off (3). Game only (1) and Grip-linked (2) remain unchanged. No format alteration to HAPT/XMUL, and HCFG Off suppresses the trigger PWM/sample paths, not grip motors. Never interpret successful commit as merely queued persistence.

Unlike upstream's zero-level heuristic, Auto means exact four-byte V2 command is independent on both trigger channels, even if both are zero. BA explicitly selects legacy grip rumble; Grip-linked explicitly selects per-side mirror and follows the original fork's side-independent threshold/duty semantics (no fallback from opposite motor). Preserve V2 2250ms lost-stop timeout and source selection while levels are zero to protect mapped zero. Reuse upstream's direct duty transfer and 30ms start boost. The custom branch deliberately differs from the vendor reference here.

Only exact zero-length, zero padded, checksummed read-only protocol versions (07) and get control (10) frames are exempted from the normal minimum length check. The original Preview4 compatibility fix leaves write validation intact. This is not a general-length bypass.

## Local verification and build

The candidate integrates `ce34df6e4fdd67d26d0ab39589363d750dbfb8fd` (reviewed opt-in custom lighting) and `c5b7146847f0e11ac6f24b3901e2b0acf251d87c` (receiver V2 latest-state repeat, including stop), plus the HCFG policy, exact Steam handshake and layer-safe control handoff described above. Existing upstream fixes cover previous IMU outlier recovery/order, queue backpressure, USB busy report retry, inactive profile cache and EF gyro alignment (upstream additionally clamps the signed minimum). No duplicates of those patches are added.

Build using the repository entry point `make -j6 dist DYNAMIC_LIGHTING=1` with the pinned existing GCC12/STM32 and SDK3.6.1/tc32 toolchain. Local `F5_TOOLS` and `PYTHON` were explicitly pointed at installed, independently tested toolchains. This candidate intentionally enables custom lighting; default `DYNAMIC_LIGHTING=0` rejects those additional records and retains HCFG v1. The default Main build also passed its check suite. This is not a new release or installation.

- Unified format/format-check: passed with pinned formatter. Lint: passed with layer check, analyzer processed Main192 sources; existing Telink SDK duplicate-include warnings were not silenced. No host ASAN/UBSAN run: system runtime libraries unavailable, so native checks used explicit `HOSTFLAGS` with normal warnings-as-errors and no sanitizer. Real MCU code compiled normally, emulator verification unchanged.
- Enabled combined `make check`: Main187 pytest, native suites, 4 layer tests; RF64 passed /2 skipped; dongle58 passed /23 skipped; linked images4 passed. Disabled-lighting Main187 pytest plus native and layer suites passed, including expected rejection of unsupported lighting records.
- `make diff DYNAMIC_LIGHTING=1 DIFF_PARTS=8`: 390068 cases,387895 agree,2173 documented exact/accepted differences, no unexplained differences. 35 additional exact reviewed cases (2 Steam,32 custom-lighting read,1 HCFG current read) are recorded separately under DV75–77; no broad acceptance rule. The differential storage fixture models initialized mocked EasyFlash, actual HCFG tests independently cover absent, malformed and refused writes, and readback CRC.
- `make verify` and `make dist DYNAMIC_LIGHTING=1` passed. Local enabled candidate image sizes/digests:

| Image | Bytes | SHA-256 |
|---|---:|---|
| F5-Main.bin | 150092 | 60b96b1e862ef3af29c76e20750e855ac57124324d899ed0451e5da0788f2e93 |
| F5-RF.bin | 27524 | 192386c39937996d51c9e4a30b87bd0b5bb8fff23197096406fbf3653c6ca38d |
| F5-Dongle.bin | 27956 | c963443efbb811b357bbe2152d29edaa2a68bcb48d7f0444c7e9bdb37b1eb8fc |

No new SI binary, physical firmware testing, flashing, installation or publishing. The same-version firmware catalog must be updated for these *new exact digests* only if a later release explicitly adopts them; no app changes were made. Current app wire contracts are preserved and validated in the firmware command emulator, but actual app/UI/Steam and wireless hardware regressions remain to be tested before release. In particular test against both older/current Steam SDL 07/10 startup, independent trigger-only/zero commands, both transports, receiver reconnect/stop repeat, HCFG per-slot persistence+all four modes, lighting A3/A4, old stock modes, and firmware rollback in a controlled hardware session.
