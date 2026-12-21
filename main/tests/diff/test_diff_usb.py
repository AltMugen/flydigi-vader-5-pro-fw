"""The update of Main through both images: the same feature reports from the
host, and what the host and the flash get to see.

Both loaders run whole, from usb_interrupt() down. Host plays the computer: it
puts packets into packet memory, sets the endpoint register as the USB
controller would and calls the interrupt. Its answers are the outcome,
together with every page erased and every halfword programmed, in order, with
address and data. The flash functions of the vendor library are stubs that
work on emulated memory.

What the flash does is a model of an STM32F1, on which nothing was checked
with this controller: a halfword that is not erased does not take data, unless
the data are zero, and a write that is not a whole aligned halfword is a bus
error. A page outside the flash fails to erase. Pages that hold the code of
the running image are logged as erased and left alone, as the emulator has to
go on.

The loader has no notion of a slot number: it always works on the spare slot,
from an offset that report 1 sets. The other slot, the activation records and
the settings are reached, in the factory image, by an offset outside the slot,
which is how the cases here ask for them.

A case is a list of steps. Its text gives each step with what the host asked
for in flash addresses, so that a rule in PENDING can tie the answers to it:
"at" has the offset as report 1 carries it and the address it stands for,
"erase" the pages from the first byte to the one after the last, "write" the
halfwords to program, "position" the offset to expect when every whole report
before it was carried out. "outside" marks a range that leaves the slot. The
answer to a step is what the host gets, then the flash operations.
"""
import struct
from binascii import crc32

import unicorn as uc

from elf import sections
from harness import Comparison, Fault, Pair, generator, parse_divergences, render, runs

# The settings are the last thing in the flash, which ends with them.
FLASH, FLASH_END, PAGE = 0x08000000, 0x08100000, 0x1000
APP, SPARE, SPARE_END = 0x08005000, 0x08040000, 0x08080000
SLOT = SPARE_END - SPARE
APP_RECORD, SPARE_RECORD, SETTINGS = 0x08003000, 0x08004000, 0x080e0000
# Neither image has code from here to the end of its slot.
CODE_END = 0x0803b000
APP_TAIL = 0x0803e000

FLASH_REGISTERS, FLASH_CONTROL, PROGRAMMING = 0x40022000, 0x40022010, 1
ERROR_PROGRAM, COMPLETE, TIMEOUT = 2, 4, 5  # FLASH_Status

SYSTEM_CONTROL, RESET_REGISTER = 0xe000e000, 0xe000ed0c
UNIQUE_ID = 0x1ffff7e8

# The USB controller: its registers by offset in their page, and the fields
# of an endpoint register.
USB_PAGE, PACKET_MEMORY = 0x40005000, 0x40006000
ENDPOINTS, CONTROL, STATUS, TABLE = 0xc00, 0xc40, 0xc44, 0xc50
RX_DONE, RX_TOGGLE, RX_STATUS, SETUP, TX_DONE, TX_TOGGLE, TX_STATUS = (
    0x8000, 0x4000, 0x3000, 0x0800, 0x0080, 0x0040, 0x0030)
FORCE_RESET = 1
BUS_RESET, BUS_SUSPEND, BUS_WAKEUP = 0x0400, 0x0800, 0x1000
HANDSHAKES = ("disabled", "stall", "nak", "ack")
PACKET = 64

POSITION, CHUNK, RECORD, ERASE, RESTART = 1, 2, 3, 4, 5
BODY = {POSITION: 8, CHUNK: 62, RECORD: 12, ERASE: 4, RESTART: 4}  # after the ID
CHUNK_DATA = 60
REPORT = 63  # what the flasher pads every report to
BUFFER_SIZE = 128  # hid_report_buffer
KNOWN = BUFFER_SIZE - 2  # bytes of a chunk in the buffer, in whole halfwords
GET, SET, CLASS_IN, CLASS_OUT = 1, 9, 0xa1, 0x21

INSTRUCTIONS = 3_000_000


def word(value):
    return struct.pack("<I", value & 0xffffffff)


class Stopped(Exception):
    """The image does not go on: a bus error, or a call that did not return."""


class Host:
    """The computer, the USB controller and the flash around one image."""

    contents = generator("usb flash").randbytes(FLASH_END - FLASH).replace(b"\xff", b"\x5a")

    def __init__(self, image):
        self.image = image
        cpu = self.cpu = image.cpu
        elf = open(image.path, "rb").read()
        assert all(APP <= at and at + len(data) <= CODE_END
                   for _, at, data in sections(elf) if at < FLASH_END), image.path
        cpu.mem_protect(FLASH, 0x40000, uc.UC_PROT_ALL)
        cpu.mem_map(SPARE, FLASH_END - SPARE)
        for start, end in ((FLASH, APP), (CODE_END, FLASH_END)):
            cpu.mem_write(start, self.contents[start - FLASH:end - FLASH])
        self.flash = bytes(cpu.mem_read(FLASH, FLASH_END - FLASH))
        cpu.mem_map(FLASH_REGISTERS, 0x1000)
        cpu.mem_map(SYSTEM_CONTROL, 0x1000)
        cpu.mem_map(UNIQUE_ID & ~0xfff, 0x1000)
        cpu.mem_write(UNIQUE_ID, struct.pack("<III", 0xfedcba98, 0x98765432, 0x11223344))
        cpu.mem_map(PACKET_MEMORY, 0x1000)
        cpu.mmio_map(USB_PAGE, 0x1000, self.read_register, None, self.write_register, None)
        cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self.program, begin=FLASH, end=FLASH_END - 1)
        cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self.system_reset, begin=RESET_REGISTER,
                     end=RESET_REGISTER)
        image.stub("FLASH_Unlock", lambda: self.lock(False), 0)
        image.stub("FLASH_Lock", lambda: self.lock(True), 0)
        image.stub("FLASH_ClearFlag", lambda flags: None, 1)
        image.stub("FLASH_ErasePage", self.erase, 1)
        image.stub("FLASH_WaitForLastOperation", self.wait, 1)
        self.registers = {}
        self.dirty = set()
        self.start()

    def start(self, state=None, blank=(), fail=None):
        """Puts the flash back, with the pages of blank erased, and the
        controller as boot() left it. fail is which flash operation fails,
        counted from 0 over every erase and every wait."""
        for page in self.dirty:
            self.cpu.mem_write(page, self.flash[page - FLASH:page - FLASH + PAGE])
        self.dirty = {page for page in blank if not APP <= page < CODE_END}
        for page in self.dirty:
            self.cpu.mem_write(page, b"\xff" * PAGE)
        registers, packets = state or ({}, bytes(0x1000))
        self.registers = dict(registers)
        self.cpu.mem_write(PACKET_MEMORY, packets)
        self.operations = []
        self.locked = True
        self.halfword = None  # programmed and not yet waited for
        self.fail = fail
        self.trouble = None
        self.restarted = False

    def save(self):
        return dict(self.registers), bytes(self.cpu.mem_read(PACKET_MEMORY, 0x1000))

    # The flash.

    def lock(self, locked):
        self.locked = locked

    def fails(self):
        """Counts one operation and says whether it is the one to fail."""
        if self.fail is None:
            return False
        self.fail -= 1
        return self.fail == -1

    def erase(self, address):
        page = address & ~(PAGE - 1)
        if self.locked:
            self.operations.append(("erase while locked", address))
        if self.fails() or not FLASH <= page < FLASH_END:
            self.operations.append(("erase failed", page))
            return TIMEOUT
        self.operations.append(("erase", page))
        if not APP <= page < CODE_END:
            self.cpu.mem_write(page, b"\xff" * PAGE)
            self.dirty.add(page)
        return COMPLETE

    def program(self, cpu, access, address, size, value, data):
        if size != 2 or address & 1:
            self.operations.append(("bus error", address))
            self.trouble = "bus error"
            cpu.emu_stop()
            return
        control = struct.unpack("<I", cpu.mem_read(FLASH_CONTROL, 4))[0]
        if self.locked or self.halfword or not control & PROGRAMMING:
            self.operations.append(("write out of turn", address))
        self.dirty.add(address & ~(PAGE - 1))
        self.halfword = address, bytes(cpu.mem_read(address, 2)), struct.pack("<H", value & 0xffff)

    def wait(self, timeout):
        failed = self.fails()
        if not self.halfword:
            if failed:
                self.operations.append(("not ready",))
            return TIMEOUT if failed else COMPLETE
        (address, before, data), self.halfword = self.halfword, None
        taken = before == b"\xff\xff" or data == b"\0\0"
        if taken and not failed:
            self.operations.append(("write", address, data))
            return COMPLETE
        self.cpu.mem_write(address, before)
        self.operations.append(("write failed", address, data))
        return ERROR_PROGRAM

    def take(self):
        """The flash operations since the last call, with those on one run of
        pages or halfwords as one: the first and the last page, or the
        address and the data. Of a write that is longer than what the host
        can put into the report buffer the first bytes, then the size and a
        checksum of all of it."""
        found, self.operations = [], self.operations
        for kind, *rest in self.operations:
            last = found[-1] if found else None
            if last and last[0] == kind == "erase" and last[2] + PAGE == rest[0]:
                last[2] = rest[0]
            elif last and last[0] == kind == "write" and last[1] + len(last[2]) == rest[0]:
                last[2] += rest[1]
            elif kind == "erase":
                found.append([kind, rest[0], rest[0]])
            else:
                found.append([kind, *rest])
        self.operations = []
        shown = []
        for operation in found:
            parts = [f"{part:08x}" if isinstance(part, int) else part for part in operation]
            if parts[0] == "write" and len(parts[2]) > KNOWN:
                parts[2:] = [parts[2][:32], len(parts[2]), f"{crc32(parts[2]):08x}"]
            shown.append(tuple(parts))
        return shown

    # The controller.

    def endpoint(self, number=0):
        return self.registers.get(ENDPOINTS + 4 * number, 0)

    def status(self):
        flags = self.registers.get(STATUS, 0)
        for number in range(8):
            endpoint = self.endpoint(number)
            if endpoint & (RX_DONE | TX_DONE):
                return flags | 0x8000 | number | (0x10 if endpoint & RX_DONE else 0)
        return flags

    def read_register(self, cpu, offset, size, data):
        value = self.status() if offset & ~3 == STATUS else self.registers.get(offset & ~3, 0)
        return value >> 8 * (offset & 3) & (1 << 8 * size) - 1

    def write_register(self, cpu, offset, size, value, data):
        assert not offset & 3 and size in (2, 4), (self.image.path, hex(offset), size)
        old = self.registers.get(offset, 0)
        if ENDPOINTS <= offset < ENDPOINTS + 32:
            # The completion flags are cleared by a zero, the toggles and
            # the states turned by a one, and SETUP is read-only.
            toggles = RX_TOGGLE | RX_STATUS | TX_TOGGLE | TX_STATUS
            value = (value & 0x070f | old & SETUP | old & value & (RX_DONE | TX_DONE) |
                     (old ^ value) & toggles)
        elif offset == STATUS:
            value &= old
        elif offset == CONTROL and value & FORCE_RESET:
            # A forced reset is reported like one on the bus.
            self.registers[STATUS] = self.registers.get(STATUS, 0) | BUS_RESET
        self.registers[offset] = value & 0xffff

    def system_reset(self, cpu, access, address, size, value, data):
        self.restarted = True
        cpu.emu_stop()

    def call(self, name):
        result = self.image.call(name, limit=INSTRUCTIONS)
        if isinstance(result, Fault) and not self.restarted:
            raise Stopped(self.trouble or result.kind)

    # The bus.

    def bus(self, event):
        self.registers[STATUS] = self.registers.get(STATUS, 0) | event
        self.call("usb_interrupt")

    def field(self, offset):
        """The address in packet memory of a field of endpoint 0's entry in
        the buffer table."""
        return PACKET_MEMORY + 2 * (self.registers.get(TABLE, 0) + offset)

    def halfword_at(self, address):
        return struct.unpack("<H", self.cpu.mem_read(address, 2))[0]

    def send(self, data, setup=False):
        """A packet to the device. A SETUP packet is always taken."""
        endpoint = self.endpoint()
        state = (endpoint & RX_STATUS) >> 12
        if not setup and state != 3:
            return HANDSHAKES[state]
        at = PACKET_MEMORY + 2 * self.halfword_at(self.field(4))
        padded = data + b"\0" * (len(data) & 1)
        for i in range(0, len(padded), 2):
            self.cpu.mem_write(at + 2 * i, padded[i:i + 2])
        count = self.field(6)
        self.cpu.mem_write(count, struct.pack("<H", self.halfword_at(count) & 0xfc00 | len(data)))
        endpoint = endpoint & ~(RX_STATUS | SETUP) | 0x2000 | RX_DONE
        if setup:
            endpoint = endpoint & ~TX_STATUS | 0x20 | SETUP
        self.registers[ENDPOINTS] = endpoint ^ RX_TOGGLE
        self.call("usb_interrupt")
        return "ack"

    def receive(self):
        """A packet from the device, or the handshake in place of one."""
        endpoint = self.endpoint()
        state = (endpoint & TX_STATUS) >> 4
        if state != 3:
            return HANDSHAKES[state]
        size = self.halfword_at(self.field(2)) & 0x3ff
        at = PACKET_MEMORY + 2 * self.halfword_at(self.field(0))
        data = b"".join(bytes(self.cpu.mem_read(at + 2 * i, 2)) for i in range(0, size, 2))[:size]
        self.registers[ENDPOINTS] = (endpoint & ~TX_STATUS | 0x20 | TX_DONE) ^ TX_TOGGLE
        self.call("usb_interrupt")
        return data

    def setup(self, kind, request, value, index, length):
        self.send(struct.pack("<BBHHH", kind, request, value, index, length), setup=True)

    def data_out(self, data):
        for at in range(0, len(data), PACKET):
            answer = self.send(data[at:at + PACKET])
            if answer != "ack":
                return f"{answer} after {at}"
        return "ok"

    def status_in(self):
        answer = self.receive()
        return "ok" if answer == b"" else answer

    def data_in(self, length):
        """The data stage of a request, up to a short packet or length."""
        got = b""
        while len(got) < length:
            packet = self.receive()
            if isinstance(packet, str):
                return packet if not got else (got, packet)
            got += packet
            if len(packet) < PACKET:
                break
        first = got[:PACKET]
        if len(got) > PACKET and got == (first * (len(got) // PACKET + 1))[:len(got)]:
            return "the same packet up to", len(got), first
        return got

    def control_out(self, kind, request, value, length=0, data=b""):
        """A whole transfer to the device, or as far as it goes."""
        self.setup(kind, request, value, 0, length)
        answer = self.data_out(data)
        return self.status_in() if answer == "ok" else answer

    def control_in(self, kind, request, value, length):
        self.setup(kind, request, value, 0, length)
        got = self.data_in(length)
        if isinstance(got, bytes) or got[0] == "the same packet up to":
            answer = self.send(b"")
            if answer != "ack":
                return got, f"status {answer}"
        return got

    def enumerate(self):
        """What a host does with a device it finds."""
        self.bus(BUS_RESET)
        return [self.control_out(0x00, 5, 7),
                self.control_in(0x80, 6, 0x100, 18), self.control_in(0x80, 6, 0x200, 255),
                self.control_out(0x00, 9, 1), self.control_in(0x81, 6, 0x2200, 103),
                self.control_in(0x80, 6, 0x302, 255)]


class Script:
    """The steps of one case and their text. It keeps the offset that the
    steps so far ask for and what they leave in the report buffer, for the
    text only: nothing here is an expected answer."""

    def __init__(self, name, blank=(), fail=None):
        self.name = name
        self.blank = blank
        self.fail = fail
        self.steps = []
        self.offset = 0
        self.buffer = bytearray(BUFFER_SIZE)

    def step(self, text, function):
        self.steps.append((text, function))
        return self

    def report(self, identity, data, text=None):
        """A SET_REPORT of all of data for the report identity. The loader
        puts every packet at the start of its buffer, so that the last one
        lies over those before it."""
        for at in range(0, len(data), PACKET):
            packet = data[at:at + PACKET]
            packet += b"\0" * (len(packet) & 1)
            self.buffer[:len(packet)] = packet
        acts = self.acts()
        return self.step(text or f"set {identity} length {len(data)}: {acts}",
                         lambda host: host.control_out(CLASS_OUT, SET, 0x300 | identity,
                                                       len(data), data))

    def acts(self):
        """What the report in the buffer asks for, and the offset after it."""
        identity, body = self.buffer[0], self.buffer[1:]
        number = struct.unpack("<I", body[:4])[0]
        address = SPARE + self.offset & 0xffffffff
        if identity == POSITION:
            self.offset = number
            return f"offset {body[:8].hex()}"
        if identity == CHUNK:
            size = number & 0xffff
            where = self.where(size)
            self.offset = self.offset + size & 0xffffffff
            halfwords = body[2:2 + size + (size & 1)]
            shown = halfwords.hex() if len(halfwords) == size + (size & 1) else "past the buffer"
            return f"write {size}{where} at {address:08x} {shown}"
        if identity == RECORD:
            return f"record {body[:12].hex()}"
        if identity == ERASE:
            first, last = address & ~(PAGE - 1), address + number & 0xffffffff & ~(PAGE - 1)
            pages = f"pages {first:08x}-{last:08x}" if first <= last else "no pages"
            return f"erase {number:08x}{self.where(number)} {pages}"
        if identity == RESTART:
            self.offset = 0
            self.buffer = bytearray(BUFFER_SIZE)
            return "restart"
        return f"nothing, report {identity:02x}"

    def where(self, size):
        """Marks a range that leaves the slot."""
        return "" if self.offset + size <= SLOT else " outside"

    def flasher(self, identity, body, length=REPORT):
        """A report as the flasher sends it, padded with zeros."""
        self.report(identity, (bytes([identity]) + body).ljust(length, b"\0"))
        text, function = self.steps[-1]
        self.steps[-1] = text.partition(": ")[2], function
        return self

    def ask(self, identity, length=REPORT, text=None):
        return self.step(text or f"get {identity} length {length}",
                         lambda host: host.control_in(CLASS_IN, GET, 0x300 | identity, length))

    def address(self):
        return SPARE + self.offset & 0xffffffff

    def at(self, offset, fill=b""):
        """Sets the offset. fill is for the rest of the first packet."""
        self.flasher(POSITION, word(offset) + bytes(4) + fill)
        text = f"at {word(offset).hex()}={self.address():08x}" + (" and fill" if fill else "")
        self.steps[-1] = text, self.steps[-1][1]
        return self

    def erase(self, size):
        return self.flasher(ERASE, word(size))

    def write(self, data, size=None, length=REPORT):
        size = len(data) if size is None else size
        return self.flasher(CHUNK, struct.pack("<H", size) + data[:length - 3], length)

    def read(self, holds=b"", length=REPORT):
        where = self.where(CHUNK_DATA)
        text = f"read{where} {self.address():08x}" + (f" {holds.hex()}" if holds else "")
        self.offset = self.offset + CHUNK_DATA & 0xffffffff
        return self.ask(CHUNK, length, text)

    def position(self):
        return self.ask(POSITION, 1 + BODY[POSITION], f"position {word(self.offset).hex()}")

    def record(self, data=None):
        return self.flasher(RECORD, data or struct.pack("<3I", 0xa5a5a5a5, 0x12345678, 138688))

    def stored(self):
        return self.ask(RECORD, 1 + BODY[RECORD], "stored record")

    def restart(self):
        return self.flasher(RESTART, bytes(4))

    def text(self):
        fail = "" if self.fail is None else f"(operation {self.fail} fails) "
        return f"{self.name}:{fail}" + "; ".join(text for text, _ in self.steps)


class Update:
    """Runs the scripts on both images and compares the answers."""

    def __init__(self, pair, comparison):
        self.pair, self.comparison = pair, comparison
        self.hosts = {image: Host(image) for image in pair.both}
        self.states = {}
        self.booted, outcomes = pair.boot(self.boot)
        self.compare("usb-enumerate", *outcomes)

    def boot(self, image, storage):
        host = self.hosts[image]
        host.start()
        host.call("usb_init")
        outcome = host.enumerate()
        self.states[image] = host.save()
        return outcome

    def run(self, script):
        def case(image, storage):
            host = self.hosts[image]
            host.start(self.states[image], script.blank, script.fail)
            outcome = []
            for _, function in script.steps:
                try:
                    answer = function(host)
                except Stopped as stopped:
                    outcome.append((f"stopped, {stopped}", *host.take()))
                    break
                outcome.append((answer, *host.take()) if not host.restarted else
                               ("restart", *host.take()))
                if host.restarted:
                    # RAM and the controller start over, the flash stays.
                    host.restarted = False
                    image.reset()
                    host.registers = {}
                    host.call("usb_init")
                    host.enumerate()
            return outcome
        self.compare(script.text(), *self.pair.run(case, start=self.booted))

    def compare(self, text, reference, image):
        """Checks a case. One that a rule describes has to differ as the rule
        says: where both answer the same, this image does what the factory
        one does, and has lost the check that the rule is about."""
        if self.comparison.check(text, reference, image):
            for family in self.comparison.families:
                if family.cases.fullmatch(text):
                    answer = render(reference)
                    self.comparison.failures.append((text, answer, answer, family.entry))


def pages(address, size):
    """The pages that size bytes from address touch."""
    return range(address & ~(PAGE - 1), address + max(size, 1), PAGE)


def flash(address, size):
    return Host.contents[address - FLASH:address - FLASH + size]


def session(script, image, get=REPORT):
    """What the flasher does with an image: rewind, erase for its length,
    write it, rewind, read it back, write the record and restart."""
    script.at(0).erase(len(image))
    for at in range(0, len(image), CHUNK_DATA):
        script.write(image[at:at + CHUNK_DATA])
    script.position().at(0)
    for _ in range(0, len(image), CHUNK_DATA):
        script.read(length=get)
    return script.position().record().stored().restart().position().stored()


def check_sessions(update):
    """Whole updates with images whose size is at the edges of a chunk and of
    a page, one started over in the middle, and the end of the largest image
    that fits the slot."""
    rng = generator("usb sessions")
    for size in (1, 2, 59, 60, 61, 119, 120, 4095, 4096, 4097, 9001):
        update.run(session(Script("usb-session"), rng.randbytes(size)))
    for size in (60, 4097):
        image = rng.randbytes(size)
        script = session(Script("usb-session"), image)
        update.run(session(script, image, get=PACKET))
    image = rng.randbytes(600)
    for done in (0, 1, 5, 9):
        for restart in (False, True):
            script = Script("usb-session").at(0).erase(len(image))
            for at in range(0, 60 * done, 60):
                script.write(image[at:at + 60])
            if restart:
                script.restart()
            update.run(session(script, image))
    last = SLOT - 5 * 60
    script = Script("usb-session").at(last & ~0xfff).erase(0xfff).at(last)
    for _ in range(5):
        script.write(rng.randbytes(60))
    script.position().at(last)
    for _ in range(5):
        script.read()
    update.run(script.position().record().stored())


# Offsets inside the slot and outside it: the end of the slot, the settings,
# the end of the flash, and, below the slot where an offset wraps around, the
# application and the activation records.
INSIDE = (0, 1, 2, 0xffe, 0xfff, 0x1000, 0x1001, 0x20000, 0x3e000, 0x3efff, 0x3f000, 0x3f001,
          0x3ffc4, 0x3fffe, 0x3ffff)
OUTSIDE = (SLOT, SLOT + 1, SLOT + 2, SLOT + PAGE, SETTINGS - SPARE, FLASH_END - PAGE - SPARE,
           APP - SPARE, APP_TAIL - SPARE, APP_RECORD - SPARE, SPARE_RECORD - SPARE,
           -PAGE, -60, -2, -1)


def check_erase(update):
    """Every offset with sizes that end before, at and after the ends of a
    page, of the slot and of the address space."""
    sizes = (0, 1, 2, PAGE - 1, PAGE, PAGE + 1, SLOT - PAGE, SLOT - 1, SLOT, SLOT + 1,
             0x7fffffff, 0x80000000, 0xfffff000, 0xffffffff)
    for offset in INSIDE + OUTSIDE:
        ends = {SLOT - offset + delta for delta in (-PAGE, -1, 0, 1)} if offset >= 0 else set()
        for size in sorted({*sizes, *(end for end in ends if end >= 0)}):
            update.run(Script("usb-erase").at(offset).erase(size).position())
    rng = generator("usb erase")
    for _ in range(runs()):
        offset = rng.randrange(SLOT)
        update.run(Script("usb-erase").at(offset).erase(rng.randrange(SLOT - offset)).position())


def check_write(update):
    """Every offset with every kind of chunk size a report can carry, over
    erased flash, then the offset the loader is left at. An odd size takes a
    whole last halfword, and an odd offset is a bus error in both images.
    Then a write over flash that is not erased."""
    rng = generator("usb write")
    offsets = INSIDE + OUTSIDE + (SLOT - 62, SLOT - 60, SLOT - 58, SLOT - 4)
    for offset in offsets:
        for size in (0, 1, 2, 3, 59, 60):
            script = Script("usb-write", blank=pages(SPARE + offset, 64))
            update.run(script.at(offset).write(rng.randbytes(size)).position())
    for _ in range(runs()):
        offset, size = 2 * rng.randrange(SLOT // 2 - 30), rng.randrange(61)
        script = Script("usb-write", blank=pages(SPARE + offset, 64))
        script.at(offset).write(rng.randbytes(size)).write(rng.randbytes(60 - size)).position()
        update.run(script.at(offset).read())
    for data in (b"\0" * 60, b"\0\0" + rng.randbytes(58), rng.randbytes(60)):
        update.run(Script("usb-write-over").at(0x100).write(data).position())


def check_chunk_size(update):
    """Sizes above the 60 bytes of a chunk: the reference programs what
    follows in its report buffer, which is the rest of the packet, what was
    in the buffer before, and past the buffer whatever SRAM holds there."""
    rng = generator("usb chunk size")
    for size in (61, 62, 63, 64, 96, 124, 125, 126, 127, 128, 129, 255, 256, 257,
                 0x7fff, 0x8000, 0xffff):
        for length in (REPORT, PACKET):
            script = Script("usb-chunk", blank=pages(SPARE, size))
            update.run(script.at(0, fill=rng.randbytes(PACKET - 9))
                       .write(rng.randbytes(61), size, length).position())


def check_read(update):
    """A chunk read at every offset, then the offset it leaves."""
    for offset in INSIDE + (SLOT - 122, SLOT - 121, SLOT - 120):
        if offset <= SLOT - 120:
            update.run(Script("usb-read").at(offset).read().position().read().position())
    for offset in (SLOT - 60, SLOT - 59, SLOT - 58, SLOT - 2, SLOT - 1, *OUTSIDE):
        if offset != APP - SPARE:  # where each image has its own code
            update.run(Script("usb-read").at(offset).read(flash(SPARE + offset, 60)).position())
    # SRAM that neither image uses, and two addresses with nothing there.
    update.run(Script("usb-read").at(0x20018000 - SPARE).read(bytes(60)).position())
    for address in (FLASH_END, 0x10000000):
        update.run(Script("usb-read").at(address - SPARE).read().position())


def check_record(update):
    """The activation record: any twelve bytes, over the old one, and its
    order against the image."""
    rng = generator("usb record")
    for data in (bytes(12), b"\xff" * 12, b"\xa5" * 4 + rng.randbytes(8), rng.randbytes(12)):
        update.run(Script("usb-record").stored().record(data).stored().record(data[::-1]).stored())
    data = rng.randbytes(60)
    for offset in (0, 0x1000, SLOT, APP_RECORD - SPARE):
        # The record does not depend on the offset, nor move it.
        update.run(Script("usb-record").at(offset).record().stored().position())
    update.run(Script("usb-record").record().at(0).erase(60).write(data).stored().position())
    update.run(Script("usb-record").restart().record().restart().stored())


def check_failures(update):
    """Each flash operation of an erase, a chunk and a record failing in
    turn, then the same again, as a host does that reads back and finds the
    data missing."""
    data = generator("usb failures").randbytes(60)
    for fail in range(5):
        script = Script("usb-fail", fail=fail).at(0x800).erase(0x2000).position().erase(0x2000)
        update.run(script)
    for size in (1, 2, 59, 60):
        for fail in range((size + 1) // 2 + 2):
            script = Script("usb-fail", blank=[SPARE], fail=fail)
            script.at(0x40).write(data[:size]).position().read(length=PACKET)
            update.run(script.at(0x40).erase(size).write(data[:size]).position().at(0x40).read())
    for fail in range(8):
        script = Script("usb-fail", fail=fail).record().stored().position()
        update.run(script.record().stored().restart().stored())


def marked(name, fill):
    """A case that starts at the offset 0x10000, over an erased page, with
    the packet filled up from the host: a report that is read past its end is
    seen to be."""
    return Script(name, blank=pages(SPARE + 0x10000, PAGE)).at(0x10000, fill)


def packets(identity, body, length):
    """length bytes of the same packet over and over. The loader is left with
    the last, on top of the one before."""
    return ((bytes([identity]) + body).ljust(PACKET, b"\0") * (length // PACKET + 1))[:length]


def check_set_lengths(update):
    """Every report at every length: from nothing to a packet, around the
    size of the report buffer and up to the longest. A report at least as
    long as its descriptor says is taken, one longer than the buffer is
    not. The reference acts on any, on what is in its buffer by then, but
    for 0xffff, which is the control code's own mark for a request that the
    class defers: it does not answer after that, not even over a bus reset."""
    fill = generator("usb set lengths").randbytes(PACKET - 9)
    data = generator("usb set lengths 2").randbytes(72)
    bodies = {POSITION: word(0x20000) + bytes(4), CHUNK: b"\x3c\0" + data[:60],
              RECORD: data[60:72], ERASE: word(0x1800), RESTART: bytes(4)}

    def bus_reset(host):
        host.bus(BUS_RESET)
        return host.control_in(0x80, 6, 0x100, 8)

    for identity, body in bodies.items():
        for length in (*range(1, PACKET + 2), 126, 127, 128, 129, 130, 191, 192, 193, 255, 256,
                       1024, 0xfffe):
            name = ("usb-short" if length <= len(body) else
                    "usb-long" if length > BUFFER_SIZE else "usb-set")
            update.run(marked(name, fill).report(identity, packets(identity, body, length))
                       .position())
        update.run(marked("usb-set", fill).report(identity, b"").position())
        script = marked("usb-lock", fill)
        script.report(identity, packets(identity, body, 0xffff), f"set {identity} length 65535")
        update.run(script.ask(POSITION, 9).step("bus reset", bus_reset).ask(POSITION, 9))


def check_get_lengths(update):
    """Every report asked for at every length, among them the ones that the
    host can only send. Past a packet both send the same one again."""
    fill = generator("usb get lengths").randbytes(PACKET - 9)
    holds = {POSITION: word(0x10000) + bytes(4) + fill,
             CHUNK: b"\x3c\0" + flash(SPARE + 0x10000, 60) + fill[-1:],
             RECORD: flash(SPARE_RECORD, 12) + fill[4:]}
    for identity in BODY:
        for length in (*range(PACKET + 2), 126, 127, 128, 129, 130, 191, 192, 193, 255, 256,
                       0xffff):
            long = length > BUFFER_SIZE and identity in holds
            script = Script("usb-get-long" if long else "usb-get").at(0x10000, fill)
            text = f"get {identity} length {length}" + (f" {holds[identity].hex()}" if long else "")
            script.ask(identity, length, text)
            if identity == CHUNK and length:
                script.offset += CHUNK_DATA
            update.run(script.position())


def check_identities(update):
    """Reports the loader does not have, by the ID of the SETUP packet, and
    a report whose first byte names another one than the SETUP packet did:
    the first byte decides what is done."""
    fill = generator("usb identities").randbytes(PACKET - 9)
    bodies = {POSITION: word(0x20000) + bytes(4), CHUNK: b"\4\0abcd", RECORD: b"A record....",
              ERASE: word(0x1000), RESTART: b"", 0: b"", 6: b"\1", 255: b"\1"}
    for asked in (0, 6, 7, 128, 255):
        for sent, body in bodies.items():
            update.run(marked("usb-unknown", fill).report(asked, packets(sent, body, REPORT))
                       .position())
        update.run(marked("usb-identity", fill).ask(asked).position())
    for asked in BODY:
        for sent, body in bodies.items():
            for length in (1 + BODY[asked], REPORT):
                update.run(marked("usb-identity", fill)
                           .report(asked, packets(sent, body, length)).position().stored())
    # The loader reads the ID alone, not the kind of report before it, nor
    # the interface.
    for kind in (0, 1, 2, 0xff):
        for index in (0, 1, 0xffff):
            def get(host, value=kind << 8 | CHUNK, index=index):
                host.setup(CLASS_IN, GET, value, index, REPORT)
                return host.data_in(REPORT), host.send(b"")
            update.run(Script("usb-identity").at(0x100)
                       .step(f"get {kind << 8 | CHUNK:04x} from {index:04x}", get).ask(POSITION, 9))


def suspend(host):
    host.bus(BUS_SUSPEND)
    host.bus(BUS_WAKEUP)
    return "awake"


# Ways to go on after a transfer that broke off.
FOLLOWING = {
    "nothing": lambda script: script,
    "configure": lambda script: script.step("configure", lambda host: host.control_out(0, 9, 1)),
    "bus reset": lambda script: script.step("bus reset", Host.enumerate),
    "suspend": lambda script: script.step("suspend", suspend),
    "read": lambda script: script.read(),
    "restart": lambda script: script.restart(),
}


def cut(script, identity, body, stage, length=REPORT):
    """A SET_REPORT that stops after stage: its SETUP packet, its first data
    packet, or all its data."""
    data = (bytes([identity]) + body).ljust(length, b"\0")

    def broken(host):
        host.setup(CLASS_OUT, SET, 0x300 | identity, 0, length)
        sent = {"setup": b"", "packet": data[:PACKET], "data": data}[stage]
        return host.data_out(sent)
    return script.step(f"set {identity} length {length} {body.hex()} up to {stage}", broken)


def check_broken_off(update):
    """Transfers that stop after each of their stages, what a host may do
    next, and the same transfer again, whole."""
    data = generator("usb broken off").randbytes(60)
    bodies = {POSITION: word(0x40) + bytes(4), CHUNK: b"\x3c\0" + data, RECORD: data[:12],
              ERASE: word(0x1000), RESTART: bytes(4)}
    for identity, body in bodies.items():
        for length, stages in ((REPORT, ("setup", "data")), (100, ("setup", "packet", "data"))):
            for stage in stages:
                for follow in FOLLOWING.values():
                    script = Script("usb-broken", blank=[SPARE]).at(0x100)
                    follow(cut(script, identity, body, stage, length))
                    script.ask(POSITION, 9).flasher(identity, body).ask(POSITION, 9).stored()
                    update.run(script)
    for identity in (POSITION, CHUNK, RECORD):
        for length in (REPORT, 100):
            for count in range(3):
                for follow in FOLLOWING.values():
                    script = Script("usb-broken").at(0x100)

                    def broken(host, identity=identity, length=length, count=count):
                        host.setup(CLASS_IN, GET, 0x300 | identity, 0, length)
                        return [host.receive() for _ in range(count)]
                    script.step(f"get {identity} length {length} for {count} packets", broken)
                    update.run(follow(script).ask(POSITION, 9).ask(identity).ask(POSITION, 9))
    # A report that broke off is carried out at the end of the next request
    # without data, on what the buffer holds by then: after a read that is the
    # chunk read out, which becomes the offset.
    for follow in ("configure", "bus reset"):
        script = Script("usb-broken").at(0x100).read()
        FOLLOWING[follow](cut(script, ERASE, word(0x1000), "setup"))
        update.run(script.ask(POSITION, 9))
    # Packets that belong to no transfer.
    for name, stray in (("data out", lambda host: host.send(b"\2\2\0ab")),
                        ("empty out", lambda host: host.send(b"")), ("in", Host.receive)):
        update.run(Script("usb-broken").at(0x100).step(f"stray {name}", stray)
                   .step(f"stray {name}", stray).ask(POSITION, 9))


def check_order(update):
    """Commands in no particular order: a few by hand, then random runs of
    everything inside the slot, some cut off and some with a flash operation
    that fails. A report that breaks off comes between two that set the
    offset, as what it does later could leave the slot otherwise."""
    rng = generator("usb order")
    data = rng.randbytes(60)
    update.run(Script("usb-order").write(data).position().stored())
    update.run(Script("usb-order").read().position())
    update.run(Script("usb-order").erase(0x1000).write(data).erase(0x1000).at(0).read())
    update.run(Script("usb-order").at(0).erase(60).write(data).at(0).write(data).position())
    update.run(Script("usb-order").at(0).erase(120).at(60).write(data).at(0).write(data)
               .at(0).read().read().position())
    update.run(Script("usb-order").at(0).erase(60).read().write(data).position()
               .at(0).read().read())

    # A report before the host has read anything from the device.
    def fresh(host):
        host.bus(BUS_RESET)
        return host.control_out(CLASS_OUT, SET, 0x300 | POSITION, REPORT,
                                b"\1\0\1".ljust(REPORT, b"\0"))
    update.run(Script("usb-order").restart().step("bus reset, position", fresh).position())

    broken = ((POSITION, bytes(8)), (CHUNK, b"\4\0abcd"), (RECORD, data[:12]),
              (ERASE, word(0x1000)))
    for _ in range(runs()):
        script = Script("usb-order", fail=rng.randrange(80) if rng.random() < 0.3 else None)
        for _ in range(rng.randrange(3, 16)):
            choice = rng.random()
            if choice < 0.2:
                script.at(rng.choice((0, 0x3c, 0x1000, 2 * rng.randrange(0x18000))))
            elif choice < 0.35:
                script.erase(rng.choice((0, 1, 60, 0x1000, rng.randrange(0x4000))))
            elif choice < 0.6:
                script.write(rng.randbytes(rng.choice((60, 60, 60, 2, 1, rng.randrange(61)))))
            elif choice < 0.75:
                script.read(length=rng.choice((REPORT, PACKET, 61, 128)))
            elif choice < 0.8:
                script.record(rng.randbytes(12))
            elif choice < 0.85:
                script.stored()
            elif choice < 0.87:
                script.restart()
            elif choice < 0.95:
                cut(script.at(0x200), *rng.choice(broken), rng.choice(("setup", "data")))
                FOLLOWING[rng.choice(list(FOLLOWING))](script).at(0x40)
            else:
                script.position()
        update.run(script.position().stored())


# What the two loaders answer differently, in the form of divergences.md and
# to be moved there. All of it is on purpose: 28f9ed5 keeps the loader inside
# its slot, and 20859a4 checks the length of a report before accepting it.
PENDING = r"""
### DV-USB-1: an erase that ends with the slot leaves the page after it

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} pages (?P<first>080[4-7][0-9a-f]000)-08080000; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} 08080000\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok \(erase {first} 0807f000\)\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The erase takes the page after the last byte along, and the factory loader does so at the end of the slot too, where that page is not part of the slot. This image stops at the last page of the slot.

### DV-USB-2: an erase of nothing at the end of the slot erases nothing

- Cases: `usb-erase:at 00000400=08080000; erase 00000000 pages 08080000-08080000; position 00000400`
- Reference: `\(\(ok\) \(ok \(erase 08080000 08080000\)\) \(040000040000000000\)\)`
- Image: `\(\(ok\) \(ok\) \(040000040000000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-1, with no page of the slot left to erase.

### DV-USB-3: an erase that leaves the slot is refused

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} outside pages (?P<first>[0-9a-f]{8})-(?P<last>080[0-9a-f]{2}000); position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} {last}\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader adds the offset and the size to the start of the slot as they come and erases what that gives: the settings above the slot, or, with an offset that wraps around, the running application, the boot code or the activation records. This image erases nothing unless the whole range is in the slot.

### DV-USB-4: an erase past the end of the flash is refused

- Cases: `usb-erase:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; erase [0-9a-f]{8} outside pages (?P<first>[0-9a-f]{8})-(?!080)[0-9a-f]{5}000; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(erase {first} 080ff000\) \(erase failed 08100000\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(04{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-3, up to the first page that is not flash, where the emulated erase fails.

### DV-USB-5: a chunk that leaves the slot is refused

- Cases: `usb-write:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; write \d+ outside at (?P<to>[0-9a-f]{7}[02468ace]) (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write {to} {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader programs a chunk wherever the offset points. This image programs nothing unless the whole chunk is in the slot, and keeps the offset.

### DV-USB-6: a chunk over the running application is refused

- Cases: `usb-write:at (?P<offset>0050fcff)=08005000; write \d+ outside at 08005000 (?P<first>[0-9a-f]{4})[0-9a-f]*; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok \(write failed 08005000 {first}\)\) \(02{offset}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-5, where the flash is not erased: the factory loader tries, and the first halfword fails.

### DV-USB-7: a chunk that leaves the slot at an odd address is refused

- Cases: `usb-write:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8}; write \d+ outside at (?P<to>[0-9a-f]{7}[13579bdf]) [0-9a-f]+; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(stopped, bus error \(bus error {to}\)\)\)`
- Image: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-5; the factory loader stops at the first halfword, as both do at an odd offset inside the slot.

### DV-USB-8: a chunk of more than 60 bytes is refused

- Cases: `usb-chunk:at 00000000=08040000 and fill; write \d+ at 08040000 (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write 08040000 {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(020000000000000000\)\)`
- Commit: `28f9ed5`
- Why: A report carries 60 bytes of the image. The factory loader programs as many as the size says and takes the rest from what its report buffer holds after them. This image refuses such a size and keeps the offset.

### DV-USB-9: a chunk longer than the report buffer is refused

- Cases: `usb-chunk:at 00000000=08040000 and fill; write \d+ at 08040000 past the buffer; position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write 08040000 (?:[0-9a-f]{252}|[0-9a-f]{64} \d+ [0-9a-f]{8})\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(ok\) \(020000000000000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-8, up to 64 KiB: the factory loader goes on into the SRAM after the buffer. What it finds there belongs to that image, so the rule leaves the data open.

### DV-USB-10: a read that leaves the slot answers with a count of zero

- Cases: `usb-read:at (?P<low>[0-9a-f]{4})(?P<high>[0-9a-f]{4})=[0-9a-f]{8}; read outside [0-9a-f]{8} (?P<holds>[0-9a-f]{120}); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(013c00{holds}\) \(01{next}00000000\)\)`
- Image: `\(\(ok\) \(010000{high}0{116}\) \(01{low}{high}00000000\)\)`
- Commit: `28f9ed5`
- Why: The factory loader reads out 60 bytes of any address, SRAM included. This image answers with a count of zero, leaves the rest of the report buffer as the host filled it, and keeps the offset.

### DV-USB-11: a read where nothing is mapped answers with a count of zero

- Cases: `usb-read:at (?P<low>[0-9a-f]{4})(?P<high>[0-9a-f]{4})=[0-9a-f]{8}; read outside [0-9a-f]{8}; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(stopped, Invalid memory read \(UC_ERR_READ_UNMAPPED\)\)\)`
- Image: `\(\(ok\) \(010000{high}0{116}\) \(01{low}{high}00000000\)\)`
- Commit: `28f9ed5`
- Why: As DV-USB-10; the factory loader runs into a bus error.

### DV-USB-12: a refused report does not set the offset

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: offset (?P<acts>[0-9a-f]{16}); position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(ok\) \(01{acts}\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The factory loader takes a SET_REPORT of any length but 0xffff, for any ID, and acts on what its buffer holds then: bytes of the report before in place of those that a short one lacks, the last packet of a long one, and whatever report the first byte names. This image stalls a report that it does not have, one that is shorter than its descriptor says and one longer than the buffer.

### DV-USB-13: a refused report does not write a chunk

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: write [1-9]\d* at (?P<to>[0-9a-f]{8}) (?P<data>[0-9a-f]+); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(ok \(write {to} {data}\)\) \(02{next}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12.

### DV-USB-14: a refused report does not write an empty chunk

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: write 0 at [0-9a-f]{8} ; position (?P=offset)`
- Reference: `\(\(ok\) \(ok\) \(02{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12.

### DV-USB-15: a refused report does not write the activation record

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: record (?P<data>[0-9a-f]{24}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok \(erase 08004000 08004000\) \(write 08004000 {data}\)\) \(03{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12.

### DV-USB-16: a refused report does not erase

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: erase [0-9a-f]{8} pages (?P<first>[0-9a-f]{8})-(?P<last>[0-9a-f]{8}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok \(erase {first} {last}\)\) \(04{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12.

### DV-USB-17: a refused report does not restart the controller

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: restart; position 00000000`
- Reference: `\(\(ok\) \(restart\) \(0{18}\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12.

### DV-USB-18: a report the loader does not have is stalled

- Cases: `usb-(?:short|long|unknown):at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d+ length \d+: nothing, report (?P<sent>[0-9a-f]{2}); position (?P=offset)`
- Reference: `\(\(ok\) \(ok\) \({sent}{offset}00000000\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-12, for a report that neither loader acts on: the factory one takes it and says nothing, so that the host believes it was carried out.

### DV-USB-19: a request for more than the report buffer is stalled

- Cases: `usb-get-long:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; get \d (?:length (?P<length>\d+)) (?P<holds>[0-9a-f]{126}); position (?P<next>[0-9a-f]{8})`
- Reference: `\(\(ok\) \(\(the same packet up to {length} 01{holds}\)\) \(01{next}00000000\)\)`
- Image: `\(\(ok\) \(stall\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The factory loader answers with the first 64 bytes of its buffer over and over. This image stalls the request, and a read does not move the offset.

### DV-USB-20: a request for 0xffff bytes does not lock endpoint 0

- Cases: `usb-get-long:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; get \d length 65535 [0-9a-f]{126}; position [0-9a-f]{8}`
- Reference: `\(\(ok\) \(nak\) \(nak\)\)`
- Image: `\(\(ok\) \(stall\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: The control code reads the length 0xffff as the mark of a request that the class defers, and takes every SETUP packet after it for that same request. The factory loader does not answer again until the controller restarts. This image stalls the request.

### DV-USB-21: a report of 0xffff bytes does not lock endpoint 0

- Cases: `usb-lock:at (?P<offset>[0-9a-f]{8})=[0-9a-f]{8} and fill; set \d length 65535; get 1 length 9; bus reset; get 1 length 9`
- Reference: `\(\(ok\) \(nak after 0\) \(nak\) \(nak\) \(nak\)\)`
- Image: `\(\(ok\) \(stall after 0\) \(01{offset}00000000\) \(1201000200000040\) \(01{offset}00000000\)\)`
- Commit: `20859a4`
- Why: As DV-USB-20, for a report from the host. Not even a bus reset ends it in the factory loader.
"""


if __name__ == "__main__":
    pair = Pair()
    comparison = Comparison("USB")
    entries, families = parse_divergences(PENDING)
    comparison.divergences.update(entries)
    comparison.families.extend(families)
    update = Update(pair, comparison)
    check_sessions(update)
    check_erase(update)
    check_write(update)
    check_chunk_size(update)
    check_read(update)
    check_record(update)
    check_failures(update)
    check_set_lengths(update)
    check_get_lengths(update)
    check_identities(update)
    check_broken_off(update)
    check_order(update)
    comparison.finish()
