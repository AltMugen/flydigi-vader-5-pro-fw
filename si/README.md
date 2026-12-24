# SI 3.6.0.5 reconstruction research

This is a **separate research contribution**, not a flashable SI firmware.
The SI companion differs from the STM32 Main and the Telink RF/dongle
firmware. This directory is deliberately disconnected from the root firmware
build, packaging and flashing flow. No modifications to the existing Main,
RF, dongle or GUI are made.

## What is here

The PASS177 snapshot includes ordinary, reviewable PI32v2 C modules and
source-only compile experiments from the independent natural-C research phase.
The modules cover Main↔SI record exchange, input/report packing, mapping
profile initialization and lane processing, lighting animation rendering
and waveform preparation, vibration status, USB configuration/requests and
bus lifecycle, startup RAM and a bounded portion of the periodic scheduler.
Function addresses and shared-RAM offsets are research provenance, not a
claim that the source is the vendor's original source.

The directory also includes the source of the offline differential scenarios,
an aggregate evidence summary, and an external-reference replay wrapper.
It contains no factory firmware image, SDK/library archive, reconstructed
machine-code blobs, compiled object or flash tool. External symbols are
deliberately unresolved in this compile-only research build. Some modules
model a scoped path through a larger function rather than all branches;
alternate/refactored modules are not intended to be linked together.

## Verification at PASS177

The offline research corpus, **outside this PR**, has an independently
reassembled/linked mixed-source app proof of **217,948/217,948 equal bytes**
and factory app SHA-256
`a567adda45609308eb4a190b43fc5af1f61669362ddbbd1b10dcc2b72cf9b62c`.
There are 188,102 bytes of corrected decoded instruction coverage:
187,828 bytes (99.8543%) are in the broad C-derived family, including
register-constrained C and manually reconciled compiler assembly; 274
bytes are genuine architectural assembly. That number is **not** an estimate
of editable, normal C or behavioral equivalence. There are also 350
unclassified textual-ISA bytes excluded from the decoded coverage metric.

The separate fixed direct compiler-matching corpus was 360 extents /
13,716 decoded bytes (7.2918%). This is not additive to the mixed proof.
The more maintainable, ordinary-C phase had at PASS177:

- 104 whole-root candidates / 12,618 distinct decoded bytes (6.71%);
  92 had every decoded instruction visited by sampled tests, not exhaustive
  state/path coverage.
- 7 scoped larger roots (12,852-byte *extent upper bound*, **not** all
  reconstructed or exercised).
- 47 replayed fixture families / 22,162 distinct original instruction bytes
  visited in successful comparisons (11.7819% of 188,102), including
  46 bytes of canonical closure; no double counting of overlapping paths.
- 36 direct compiler-exact natural-C roots / 1,210 bytes (0.6433%),
  already represented in the mixed proof; 810 bytes overlap the fixed
  direct corpus.

See `research/evidence-summary.json` for the precise category breakdown and
family-level test counts. For example, PASS177 compared 1,600 synthetic
USB device lifecycle and EP0 bus state scenarios (all passed) and covered
548 newly visited decoded instruction bytes. Earlier cases cover profile
lanes, Main exchange, lighting, and battery thresholds. Physical ADC,
USB/transfers, RF, flash, reset, task execution and GPIO effects are
**not** validated by these fixtures; such calls are captured or modeled at
explicit synthetic boundaries. The verified stock behavior is preserved in
the tested domains; this PR does not introduce lighting or charging effects.

The mixed whole-app result is a research finding, **not reproducible from this
PR alone**. It depends on a locally authorized stock reference app, the
independent PI32v2 decoder/oracle, pinned SDK/toolchain artifacts, generated
layout and classified data definitions that are not distributed here. The
natural-C alternatives in this directory were not substituted into the
mixed reference link and need further ABI/placement/behavior verification.
There is no full normal-C app build or safe-to-flash SI image in this PR.
No hardware flash was attempted.

## Reproduction

A PI32v2 Jieli-compatible clang (the research used the 20260730.1 Linux
toolchain) is required. Set its path explicitly; no download is performed:

```sh
export PI32_CLANG=/path/to/pi32v2/bin/clang
sh si/research/maintainable/compile.sh
```

This independently compiles each ordinary C unit to an object. It does not
link firmware or use a stock binary as compiler input. Objects are ignored
by git. External symbols and mutually exclusive variants are expected.

For differential reproduction, an existing, separately authorized SI
static-audit workspace including the original reference, PI32v2 decoder,
and `matching-dot/native-pass66/batch66.py` and its dependencies is required.
The external oracle's toolchain and object references must already resolve.
The wrapper makes a disposable staged copy of this contribution and links
only the external audit directories read-only by convention; it does not
modify the original corpus:

```sh
export SI_AUDIT_DIR=/path/to/authorized/si-static-audit
sh si/research/run-differential.sh usb_standard
```

Choose the family name from the `replay_families` list in the evidence summary
(e.g. `usb_device_event`, `usb_bus_state`, `main_battery`,
`profile_index`, `mapped_analog_output`). The wrapper runs just the
selected verified family. The reference corpus is not in this PR, so this
is an opt-in, local reproduction path, not a standalone CI test.

## Review and next steps

Please review the original natural-C contributions and the diagnostic
boundaries first. Vendor material and licensing need separate consideration;
this contribution makes no claim to license or redistribute factory
firmware/SDK code. The repository's NOTICE already distinguishes original
contributions from vendor material. A full normal-C link and tests on real
hardware, followed by a specifically approved SI flashing process, are
separate future work.
