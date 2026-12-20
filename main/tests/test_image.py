"""Check what the boot code and the update path need from the linked image."""
import struct
import sys
from pathlib import Path

from elf import SRAM, sections, sym

APP, SPARE, FLASH_END = 0x08005000, 0x08040000, 0x08100000
RAM_END = SRAM + 0x10000


def check_slot(image):
    # The boot code copies an update over this slot and the spare slot follows it.
    assert len(image) <= SPARE - APP
    assert len(image) % 4 == 0
    print(f"Image of {len(image)} bytes fits the {SPARE - APP}-byte slot passed")


def check_vectors(image, elf):
    stack, reset = struct.unpack_from("<II", image)
    # The boot code starts the application only if the stack pointer has this form.
    assert stack >> 18 == 0x800
    assert stack == sym("_estack") and stack % 8 == 0
    assert reset == sym("Reset_Handler") | 1
    end = APP + len(image)
    # The code follows the vector table, after alignment padding at most.
    (code,) = [address for name, address, _ in sections(elf) if name == ".text"]
    assert 0 <= code - (sym("Boot_Entry") + 4) < 8
    count = (sym("Boot_Entry") - APP) // 4
    for i, vector in enumerate(struct.unpack_from(f"<{count}I", image)[1:], 1):
        assert vector == 0 or (vector & 1 and code <= vector < end), i
    assert sym("vectors") == APP and sym("Boot_Entry") == APP + 0x1e0
    print("Stack pointer, reset vector, handlers and entry addresses passed")


def check_memory():
    assert SRAM == sym("_sdata") < sym("_edata") <= sym("_sbss")
    assert sym("_heap_start") < sym("_heap_end") < sym("_estack") <= sym("_ebss") <= RAM_END
    print("SRAM sections, heap and stack bounds passed")


def check_update(image):
    # Slot 0 is the spare one the loader writes. Slot 1 is this application.
    regions = struct.unpack_from("<6I", image, sym("regions") - APP)
    assert regions == (SPARE, 0x0807ffff, 0x08004000, APP, SPARE - 1, 0x08003000)
    slots = struct.unpack_from("<2I", image, sym("image_regions") - APP)
    assert slots == (sym("regions") + 12, sym("regions"))
    names = ("set_position", "read_position", "write_image", "read_image",
             "write_metadata", "read_metadata", "erase_image", "reset_device")
    # The table of report handlers is constant, so it is read from the image.
    at = sym("hid_features") - APP
    assert 0 <= at <= len(image) - 32
    assert struct.unpack_from("<8I", image, at) == tuple(sym(name) | 1 for name in names)
    print("Update slots, activation records and loader report handlers passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    path = Path(sys.argv[1])
    elf, image = path.read_bytes(), path.with_suffix(".bin").read_bytes()
    check_slot(image)
    check_vectors(image, elf)
    check_memory()
    check_update(image)
