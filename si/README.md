# SI 3.6.0.5 reconstruction research — PASS262 checkpoint

**Draft, source-only research. Not a complete or flashable SI firmware.**

SI is the PI32v2 companion chip, separate from the STM32 Main and Telink
RF/receiver firmware. This directory is deliberately disconnected from the
production build, packaging and flashing flow. No Main, RF, dongle or GUI
changes are made here. Addresses and ABI observations are research provenance,
not a claim that this is the original vendor source. The reconstruction and
research tooling are AI-assisted; actual compiler and differential checks are
reported separately from generated source and inferred behavior.

## What's in this checkpoint

- `research/maintainable/`: 91 ordinary C modules/refactors for Main/SI record
  exchange, input/mapping, lighting and vibration, USB/EP0 and startup.
- `research/typed/`: 119 additional independent C modules and model shims from
  completed PASS194–246, covering the companion's scheduler, records, state,
  USB and Bluetooth software paths. Four are **host-only** model shims; do not
  treat them as target firmware. A module dependent on raw stock flash packet
  templates is deliberately omitted.
- `research/direct/`: 22 selected, low-level direct compiler experiments from
  PASS248–262. These can be inspected as C, but include unresolved ABI symbols,
  register-like variables and mutually exclusive compiler/layout alternatives.
  They are not a complete native link.
- `research/typed-fixtures/`: 110 typed scenario sources plus two architecture
  modeling helpers. They rely on an external authorized audit corpus and, for
  some families, additional native objects/models not in this PR. Only the
  documented replay entry points below were rerun from this snapshot.
- `research/evidence-pass262-summary.json` and
  `research/evidence-direct-pass262.json`: aggregate evidence and redacted direct
  extent ledger (counts, hashes, offsets and pointers to included source).
  The older PASS177 evidence remains as a historical/replay reference.

This contribution publishes independent source and research results only. It
excludes proprietary reference images, firmware dumps, raw original packet
blobs, SDK/library objects and vendor source, generated target objects, the
mixed reconstructed image/assembly corpus, hardware flash tools, personal
lighting variants and any device-specific data. The externally held reference
and its hashes are not included binaries. This is not permission to redistribute
vendor material.

## Evidence at the fixed PASS262 cutoff

The following metrics describe different evidence layers of the **private,
independently verified offline corpus outside this PR**, not percentages of
editable source provided by this PR. The denominator for instruction coverage
is 188,102 distinct decoded instruction bytes, not the whole flash size.

| Evidence | Result | Meaning |
| --- | ---: | --- |
| Mixed whole-app link | 217,948 / 217,948 bytes; 0 differences | Byte-identical to stock, using constrained/generated C and assembly reconciliation; **not** a normal C build |
| Broad C-derived mixed family | 187,828 / 188,102 (99.8543%) | Includes mechanically constrained C and manually reconciled compiler assembly; not maintainable-C coverage |
| Architectural assembly in mixed proof | 274 / 188,102 bytes | Includes architecture-specific paths; not the entire amount of assembly involved in the mixed reconstruction |
| Direct compiler-exact C | 21,902 / 188,102 (11.643683%) | 565 disjoint entries: 563 complete roots and two distinct terminal shared-tail helpers; compiled C and normal relocations, no post-compiler opcode rewriting |
| Direct subset with no listed architecture ops | 19,688 bytes | Still not necessarily high-level or independently behavior-proved C |
| Independently replayed sampled execution | 81,028 / 188,102 (~43.08%) | PASS246 union of original instruction bytes visited during successful comparisons, not exhaustive state/path equivalence |
| Additional SDK-derived sampled evidence | 470 bytes, separate | Combined sampled union 81,498 bytes (~43.33%); distinct from direct-compiler evidence |

The 350 orphan/unclassified textual-ISA bytes are excluded from decoded
coverage. Mixed whole-app SHA-256:
`a567adda45609308eb4a190b43fc5af1f61669362ddbbd1b10dcc2b72cf9b62c`.
The immutable mixed reference manifest SHA-256 is
`528f404cb061204a7e4e3d73bcbaa2b2fa8ae334d897df143884c8fde62e7103`;
PASS262 private direct ledger SHA-256 is
`fbef08f99d18f8e6d6252220f7aeb2f4cef12359dde71da5a2624316121a9adb`.
The original mixed reference link and each completed direct-ledger extension
were independently replayed and reproduced the same 217,948 bytes in memory.
The direct ledger includes 1,121 recorded ordinary relocations (type 2: 811;
type 5: 310) and 57 proven implicit local edges. No unique-address-only
matches are counted. The two terminal helper entries are disjoint from
complete roots, not an increase in the claimed number of complete functions.

This PR includes source corresponding to 92 direct ledger entries / 3,702
decoded bytes (across ordinary, typed and selected compiler experiments).
The remaining direct ledger entries are included as redacted evidence only;
large generated/register-level corpora and SDK-derived units remain external.
Direct-exact and sampled-execution evidence overlap. **Do not add them.**
Behavioral fixtures use finite, synthetic RAM and explicit hardware-call
boundaries. Byte comparison does not alone validate all ABI contracts,
interrupt timing, concurrency, peripherals or behavior on hardware.

## Physical research — separate from submitted code

A real 10 KiB SI MaskROM was read independently twice; its startup/normal
application path was compared with the reference SDK. 10,046 of 10,240 bytes
matched, the other 194 were localized to startup redirection and additional
hardware configuration/interrupt handling. The normal application loader and
CRC routines match. Actual-decoded boot/OTA replay is still a model and does
not establish recovery for a corrupted application on every physical board.

Two separately scoped **data-only lighting edits** (no rebuilt executable C)
were then installed on a single real controller with full backup, verified
sector readback and two complete post-write reads. Both resulting images
matched their respective intended contents and returned to normal operation;
the expected visual behavior was confirmed. That is evidence for the narrow
configuration/flash workflow and data changes on this board only, **not** a
hardware test of the recovered C implementation or blanket validation of a
custom firmware updater. No controller-specific images or identifiers are
published here. A guaranteed independent recovery path for an arbitrary
non-booting SI is still unproven.

Generic renderer/DMA/dirty-frame optimization research remains in a separate
experimental workspace. No optimized executable image is integrated here;
placement, hardware timing, wake behavior and full-system regressions remain
open. No claim of improved input latency, lower power or flash reliability.

## Reproduction from this PR

Set an existing Jieli-compatible PI32v2 compiler explicitly. The research used
the 20260730.1 Linux toolchain. No download is performed. This compiles research
units independently, without a stock binary as compiler input or a firmware
link; unresolved symbols and mutually exclusive variants are expected.

```sh
export PI32_CLANG=/path/to/pi32v2/bin/clang
sh si/research/maintainable/compile.sh
python3 -B si/research/compile-extended.py
```

Freshly rerun from this checkout: 91 maintainable PI32v2 units, 115 additional
typed PI32v2 units, 4 host-model units (`CC`, default `cc`), and 22 selected
direct PI32v2 units; all compiled successfully. The extra compiler test uses
a temporary directory and deletes its objects. The maintainable script leaves
ignored objects beside its source. Compilation is a smoke test, **not** a
full-image matching link or a semantic proof. The root production build and
its hardware validation were not run for this isolated research snapshot.

For the external-oracle fixtures, a separately authorized SI static-audit
workspace with the stock reference and independent PI32v2 decoder/oracle is
required (including `matching-dot/native-pass66/batch66.py` and dependencies).
The wrappers stage a disposable copy, using external material by reference,
not touching the physical device. No reference corpus is included in this PR.

```sh
export SI_AUDIT_DIR=/path/to/authorized/si-static-audit
sh si/research/run-differential.sh usb_standard
sh si/research/run-typed-record-parse.sh
```

Freshly rerun from the submitted sources: USB standard 1,344 comparisons;
PASS246 RAM record parsing 3,840 comparisons, zero mismatches/refusals. The
first wrapper retains the PASS177 allowlist; the second is a deliberately
narrow newer fixture. Other included typed-fixture scripts document tested
scopes but are not a turnkey replay suite of the entire private corpus.

Please review the independent C, named ABI boundaries and research metric
separation first. Completing a maintainable full link, hardware validation
and recovery is separate work. There is no flashable SI image in this PR.
