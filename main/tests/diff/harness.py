"""Run the same inputs through this image and the factory one and compare what
comes out.

Each test file runs with two arguments, the ELF of this image and that of the
factory image (REF_ELF). Only what crosses a boundary whose format has not
changed is compared: frames, replies, flash records and profile blobs. RAM
structs are not, as their layout differs between the two images.
"""
import json
import os
import random
import re
import struct
import sys
import tomllib
import zlib
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

from elf import SRAM, symbols
from test_command import BUFFER, END, PACKET, STACK, Firmware
import symbols as renames

SRAM_SIZE = 0x20000
# What differs from the factory image on purpose: the reasons and the rules,
# and the answers of single cases. README.md describes both.
DIVERGENCES = Path(__file__).with_name("divergences.toml")
RECORDED = Path(__file__).with_name("divergences.jsonl")
RULE = {"cases", "reference", "image"}

# What the reference image fills in at boot and this one has as a constant
# table: the factory image registers its command handlers one by one from
# protocol_init(). Named as in the reference image, called in its order.
REFERENCE_SETUP = ("register_key_events", "init_commands")

# The setters of the connection mode and the transport. The reference keeps
# both in its link state as well as in the status, this image only in the
# status, so each is set by the image's own setter.
MODE_SETTERS = {True: ("set_link_mode", "set_transport"),
                False: ("status_mode", "status_transport")}

# The peripheral registers that map_peripherals() makes plain memory: APB1,
# APB2 and the AHB block after them (DMA, RCC, the flash interface, CRC).
PERIPHERALS, PERIPHERALS_SIZE = 0x40000000, 0x30000


class Image:
    """One image in the emulator, with its own symbol table. The reference
    image looks up a name of this image under its old name from symbols.py."""

    def __init__(self, path, reference):
        elf = Path(path).read_bytes()
        self.path = path
        self.reference = reference
        self.symbols = symbols(elf)
        self.firmware = Firmware(elf)
        self.cpu = self.firmware.cpu
        self.hooks = {}
        self.peripherals = False
        if reference:
            for name in REFERENCE_SETUP:
                assert not isinstance(self.run(self.symbols[name]), Fault), name
        self.pristine = bytes(self.cpu.mem_read(SRAM, SRAM_SIZE))

    def sym(self, name):
        if self.reference:
            name = renames.RENAMED.get(name, name)
        return self.symbols[name]

    def has(self, name):
        if self.reference:
            name = renames.RENAMED.get(name, name)
        return name in self.symbols

    def reset(self, ram=None):
        """Put RAM back as the ELF loads it, after REFERENCE_SETUP in the
        reference and before any other init code, or as ram, a copy that
        save() took. Stubs stay in place."""
        self.cpu.mem_write(SRAM, self.pristine if ram is None else ram)

    def save(self):
        return self.read(SRAM, SRAM_SIZE)

    def stub(self, name, function, nargs):
        """Puts function in place of the function name. A later stub of the
        same function replaces this one."""
        entry = self.sym(name)
        if entry in self.hooks:
            self.cpu.hook_del(self.hooks[entry])
        self.hooks[entry] = self.firmware.stub(entry, function, nargs)
        return self.hooks[entry]

    def set_mode(self, mode, transport):
        """Puts the device in mode over transport with this image's own
        setters, see MODE_SETTERS."""
        for name, value in zip(MODE_SETTERS[self.reference], (mode, transport)):
            assert not isinstance(self.call(name, value), Fault), (self.path, name)

    def map_peripherals(self):
        """Maps the peripheral registers as plain memory, for a test whose
        code touches one on its way, such as the pin that selects a chip on
        a bus. Without it such an access is a fault. Once mapped they stay,
        and keep what was written to them."""
        if not self.peripherals:
            self.cpu.mem_map(PERIPHERALS, PERIPHERALS_SIZE)
            self.peripherals = True

    def call(self, name, *args, limit=500000):
        """Run a function and return R0, or a Fault if the emulator stopped
        anywhere other than at the return."""
        return self.run(self.sym(name), *args, limit=limit)

    def run(self, entry, *args, limit=500000):
        cpu = self.cpu
        for i, value in enumerate(args[:4]):
            cpu.reg_write(UC_ARM_REG_R0 + i, value & 0xffffffff)
        for i, value in enumerate(args[4:]):
            cpu.mem_write(STACK + 4 * i, struct.pack("<I", value & 0xffffffff))
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        try:
            cpu.emu_start(entry | 1, END, count=limit)
        except uc.UcError as error:
            return Fault(str(error))
        if cpu.reg_read(UC_ARM_REG_PC) != END:
            return Fault("instruction limit")
        if cpu.reg_read(UC_ARM_REG_SP) != STACK:
            return Fault("stack not balanced")
        return cpu.reg_read(UC_ARM_REG_R0)

    def read(self, address, size):
        return bytes(self.cpu.mem_read(address, size))

    def write(self, address, data):
        self.cpu.mem_write(address, bytes(data))

    def string(self, address, limit=64):
        data = self.read(address, limit)
        return data[:data.index(0)].decode("latin-1") if 0 in data else data.decode("latin-1")


class Fault:
    """The emulator stopped a call. Two faults compare equal by their kind
    only, since the address where each image stops differs."""

    def __init__(self, kind):
        self.kind = kind

    def __eq__(self, other):
        return isinstance(other, Fault) and other.kind == self.kind

    def __repr__(self):
        return f"fault({self.kind})"


class Storage:
    """EasyFlash in Python, the same for both images. Records are keyed by
    the key string, not by its address, and every write and delete is logged
    in order."""

    def __init__(self, image):
        self.image = image
        self.records = {}
        self.log = []
        image.stub("ef_get_env_blob", self.get, 4)
        image.stub("ef_set_env_blob", self.set, 3)
        image.stub("ef_del_env", self.delete, 1)
        # The stock comparison stands in for a working EasyFlash instance.
        # New private named records explicitly check its initialization flag.
        # Reflect the already mocked, initialized environment, without
        # bypassing record decoding or private-feature logic.
        if image.has("storage_is_ready"):
            image.write(image.sym("storage_is_ready"), b"\1")
            image.pristine = image.save()

    def get(self, key, out, capacity, saved):
        value = self.records.get(self.image.string(key))
        if value is None:
            return 0
        if saved:
            self.image.write(saved, struct.pack("<I", len(value)))
        size = min(capacity, len(value))
        self.image.write(out, value[:size])
        return size

    def set(self, key, data, size):
        name = self.image.string(key)
        self.records[name] = self.image.read(data, size) if size else b""
        self.log.append(("set", name, self.records[name]))
        return 0

    def delete(self, key):
        name = self.image.string(key)
        self.records.pop(name, None)
        self.log.append(("delete", name))
        return 0


class Pair:
    """This image and the reference one, with the same stubs on both.
    ticks() answers now, or what now() returns if it is a function."""

    def __init__(self, now=0):
        if len(sys.argv) != 3:
            raise SystemExit(f"usage: {sys.argv[0]} image.elf reference.elf")
        self.image = Image(sys.argv[1], reference=False)
        self.reference = Image(sys.argv[2], reference=True)
        self.both = (self.reference, self.image)
        for name in renames.RENAMED:
            assert self.image.has(name), f"symbols.py: {name} is not in this image"
            assert self.reference.has(name), f"symbols.py: {renames.RENAMED[name]} is not in the reference"
        self.storage = [Storage(image) for image in self.both]
        for image in self.both:
            image.stub("ticks", now if callable(now) else lambda: now, 0)
            image.stub("trace_log", lambda *args: None, 4)
        # Hardware the reference reads where this image does not.
        self.reference.stub("board_pin_status", lambda: 0, 0)

    def stub(self, name, function, nargs):
        """The same Python function on both images. It gets the image as its
        first argument."""
        for image in self.both:
            image.stub(name, lambda *args, image=image: function(image, *args), nargs)

    def trace(self, function):
        """Hands every trace line to function(image, text, *args) in place of
        the stub that drops them: text is the format string, and args are
        the three arguments that follow it in registers. The host reads these
        lines, so they are an outcome."""
        def trace(image, text, *args):
            return function(image, image.string(text, 128), *args)
        self.stub("trace_log", trace, 4)

    def map_peripherals(self):
        """Image.map_peripherals() on both images."""
        for image in self.both:
            image.map_peripherals()

    def run(self, case, records=None, start=None):
        """Run case(image, storage) on each image from a fresh RAM, with
        flash holding records, and return the two outcomes, reference
        first. With a start from boot(), each image begins where its setup
        left RAM and flash instead, with records added to that flash."""
        outcomes = []
        for index, (image, storage) in enumerate(zip(self.both, self.storage)):
            ram, flash = start[index] if start else (None, {})
            image.reset(ram)
            storage.records = {**flash, **(records or {})}
            storage.log = []
            outcomes.append(case(image, storage))
        return outcomes

    def boot(self, setup, records=None):
        """Run setup(image, storage) on each image as run() does and keep
        the RAM and the flash it leaves, for run() to start from. The same
        init code in both images gives a state that neither test has to
        fake: settings loaded, the device identified, queues empty. Returns
        the start and the two outcomes of setup."""
        start = []
        outcomes = []
        for image, storage in zip(self.both, self.storage):
            image.reset()
            storage.records = dict(records or {})
            storage.log = []
            outcomes.append(setup(image, storage))
            start.append((image.save(), dict(storage.records)))
        return start, outcomes


def render(outcome):
    """One line for an outcome: bytes as hex, numbers as they are, nested
    tuples and lists in brackets."""
    if isinstance(outcome, (bytes, bytearray)):
        return outcome.hex()
    if isinstance(outcome, (tuple, list)):
        return "(" + " ".join(render(part) for part in outcome) + ")"
    return str(outcome)


class Family:
    """An entry of divergences.toml for a family of cases. cases is a regular
    expression that a whole case must match, and reference and image are
    regular expressions that the whole of each answer must match. In the two
    answers, {name} stands for the text that the group (?P<name>...) of cases
    matched, taken literally, so that the rule can tie an answer to the
    input."""

    PLACEHOLDER = re.compile(r"\{([A-Za-z_]\w*)\}")

    def __init__(self, ident, entry):
        self.ident = ident
        try:
            self.cases = re.compile(entry["cases"])
            self.answers = (entry["reference"], entry["image"])
        except (KeyError, re.error) as error:
            raise ValueError(f"divergences.toml: {ident}: {error}") from None
        for answer in self.answers:
            for name in self.PLACEHOLDER.findall(answer):
                if name not in self.cases.groupindex:
                    raise ValueError(f"divergences.toml: {ident}: no group {name} in cases")

    def accepts(self, case, reference, image):
        """Whether case is of this family and both answers follow the rule."""
        match = self.cases.fullmatch(case)
        if not match:
            return False
        groups = match.groupdict()

        def pattern(answer):
            return self.PLACEHOLDER.sub(lambda name: re.escape(groups[name[1]] or ""), answer)

        return all(re.fullmatch(pattern(answer), actual)
                   for answer, actual in zip(self.answers, (reference, image)))


def parse_divergences(entries, recorded, accepting=None):
    """What divergences.toml and divergences.jsonl hold, from their text: the
    recorded answers by case, and the families. Every entry says what
    differs, in which commit and why. One with a rule is a family; one
    without stands for the cases recorded under its name and has at least
    one. A run that records cases does not ask for that: it may be about
    to give an entry its first case, or to take the last one from another."""
    families, plain = [], set()
    for ident, entry in tomllib.loads(entries).items():
        if not re.fullmatch(r"DV-\d+", ident) or not isinstance(entry, dict):
            raise ValueError(f"divergences.toml: {ident}: want a table named DV-<n>")
        for key in ("title", "commit", "why"):
            if not isinstance(entry.get(key), str) or not entry[key]:
                raise ValueError(f"divergences.toml: {ident}: no {key}")
        if RULE & entry.keys():
            families.append(Family(ident, entry))
        else:
            plain.add(ident)
    if accepting is not None and accepting not in plain:
        raise ValueError(f"divergences.toml: {accepting}: want an entry without a rule to record cases for")
    cases = {}
    for line in recorded.splitlines():
        record = json.loads(line)
        if record["entry"] not in plain:
            raise ValueError(f"divergences.jsonl: {record['entry']} is not an entry without a rule")
        cases[record["case"]] = record
    unused = plain - {record["entry"] for record in cases.values()}
    if unused and accepting is None:
        raise ValueError(f"divergences.toml: {', '.join(sorted(unused))}: neither a rule nor a recorded case")
    return cases, families


def record_cases(ident, failures, path=RECORDED):
    """Records the answers of the failed cases under the entry, in place of
    what the file had for the same cases. The file is sorted, so that the
    same cases always give the same file."""
    records = {record["case"]: record
               for record in map(json.loads, path.read_text(encoding="utf-8").splitlines())}
    for case, reference, image, _ in failures:
        records[case] = {"entry": ident, "case": case, "reference": reference, "image": image}
    ordered = sorted(records.values(), key=lambda record: (int(record["entry"][3:]), record["case"]))
    path.write_text("".join(json.dumps(record, ensure_ascii=False) + "\n" for record in ordered),
                    encoding="utf-8", newline="\n")


class Comparison:
    """Collects the cases of one test file and fails it at the end if any
    case differs without being recorded, or if a recorded case no longer
    gets the recorded answers. An answer recorded for the case itself
    decides alone; otherwise a family whose rule the answers follow accepts
    the case. With DIFF_ACCEPT=DV-<n> the cases that would fail are recorded
    under that entry instead."""

    def __init__(self, name):
        self.name = name
        self.cases = 0
        self.failures = []
        self.accepted = 0
        self.accept = os.environ.get("DIFF_ACCEPT") or None
        try:
            self.divergences, self.families = parse_divergences(
                DIVERGENCES.read_text(encoding="utf-8"), RECORDED.read_text(encoding="utf-8"),
                self.accept)
        except ValueError as error:
            raise SystemExit(str(error)) from None
        part, parts = map(int, os.environ.get("DIFF_PART", "1/1").split("/"))
        if not 1 <= part <= parts:
            raise SystemExit(f"DIFF_PART={part}/{parts}: want i/n with i from 1 to n")
        self.part, self.parts = part - 1, parts

    def takes(self, case):
        """Whether the case belongs to the part that DIFF_PART=i/n names. A
        long test asks this before it runs a case; each case is in one part
        and one only, whatever the order. Without DIFF_PART it is always
        true."""
        return zlib.crc32(case.encode()) % self.parts == self.part

    def check(self, case, reference, image):
        self.cases += 1
        if reference == image:
            return True
        expected = self.divergences.get(case)
        actual = (render(reference), render(image))
        if expected:
            if (expected["reference"], expected["image"]) == actual:
                self.accepted += 1
                return False
        elif any(family.accepts(case, *actual) for family in self.families):
            self.accepted += 1
            return False
        self.failures.append((case, *actual, expected))
        return False

    def finish(self):
        if self.failures and self.accept:
            record_cases(self.accept, self.failures)
            print(f"{self.name}: {len(self.failures)} cases recorded under {self.accept}")
            self.accepted += len(self.failures)
            self.failures = []
        for case, reference, image, expected in self.failures[:int(os.environ.get("DIFF_SHOW", 20))]:
            print(f"DIVERGENCE {case}")
            print(f"  reference {reference}")
            print(f"  image     {image}")
            if expected:
                print(f"  divergences.jsonl has other answers for this case, under {expected['entry']}")
        if self.failures:
            raise SystemExit(f"{self.name}: {len(self.failures)} of {self.cases} cases differ")
        agree = self.cases - self.accepted
        accepted = f", {self.accepted:,} differ as recorded" if self.accepted else ""
        print(f"{self.name}: {agree:,} cases agree{accepted}")


def runs(default=200):
    """How many random inputs a generator adds to its boundary ones, from
    DIFF_RUNS."""
    return int(os.environ.get("DIFF_RUNS", default))


def generator(name):
    """A random generator whose sequence depends only on DIFF_SEED and the
    name, so that a case comes back the same on the next run."""
    seed = int(os.environ.get("DIFF_SEED", 7228))
    return random.Random(seed ^ zlib.crc32(name.encode()))


EDGE_BYTES = (0x00, 0x01, 0x7f, 0x80, 0xfe, 0xff)


def payloads(name, limit, count=None):
    """Payloads of every length up to limit: each edge byte repeated, a
    counting pattern, then count random ones (DIFF_RUNS if not given)."""
    yield b""
    for size in range(1, limit + 1):
        for edge in EDGE_BYTES:
            yield bytes([edge]) * size
        yield bytes(range(1, size + 1))
    rng = generator(name)
    for _ in range(runs() if count is None else count):
        yield rng.randbytes(rng.randrange(limit + 1))


def request(command, data=b"", length=None, checksum=None):
    """A 32-byte request frame: 5a a5, command, length, payload, checksum.
    length and checksum, when given, replace the right ones."""
    frame = bytes([0x5a, 0xa5, command, len(data) + 2 if length is None else length]) + data
    assert len(frame) <= 31
    frame = frame.ljust(31, b"\0")
    return frame + bytes([sum(frame[2:]) & 255 if checksum is None else checksum])


def exchange(image, frame):
    """Hand a request frame to dispatch_command and return what it returned
    and the 32 bytes it left in the reply buffer, plus the byte after it."""
    image.write(BUFFER, frame)
    image.write(PACKET, b"!" * 33)
    result = image.call("dispatch_command", BUFFER, PACKET)
    return result, image.read(PACKET, 33)

