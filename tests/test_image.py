"""Check the ELF load image, OTA header, CRC and B80 memory constraints."""

from match import ELF, TARGET, package, payload, read_object, sections


def swire_control_loads(raw):
    """Find code that loads the address of the register which can turn off
    programming through USB D+. The SDK's startup code does that unless it is
    built with DP_THROUGH_SWIRE_DIS=0, and these devices have no other debug pin."""
    words = [o for o in range(0, len(raw) - 3, 4) if raw[o:o + 4] == bytes.fromhex("b1008000")]
    loads = []
    for o in range(0, len(raw) - 1, 2):
        op = int.from_bytes(raw[o:o + 2], "little")
        # tloadr rN, [pc, #imm8 * 4]
        if op >> 11 == 1 and ((o + 4) & ~3) + (op & 0xFF) * 4 in words:
            loads.append(o)
    return loads


def check():
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = ELF.read_bytes()
    raw = ELF.with_suffix(".raw").read_bytes()
    image = ELF.with_suffix(".bin").read_bytes()
    assert raw == payload(elf), "objcopy output differs from load segments"
    assert image == package(raw), "invalid header, length, padding or CRC"

    # The upper slot starts at 0x10000. Leave the pairing record and
    # settings sectors intact whichever slot is active.
    first_record = 0x1A000 if TARGET == "controller" else 0x1F000
    assert 0x10000 + len(image) <= first_record, "image overlaps persistent data"
    assert not swire_control_loads(raw), "image writes the D+ programming control register"
    rows = sections(elf)
    version, = [data for name, _, data, _ in rows if name == ".sdk_version"]
    assert version.startswith(b"$$$tc_platform_sdk_B80_S2_V3.6.1$$$"), "expected B80 SDK 3.6.1"
    bss_end, = [addr + hdr[5] for name, addr, _, hdr in rows if name == ".bss"]
    free = 0x844000 - bss_end
    assert free > 600, "B80 stack space below the SDK limit"

    dma = (dict(receive_buffer=64, tx=2 * 40, pair_packet=14, uart_rx_frame=132, uart_tx_frame=132)
           if TARGET == "controller" else dict(slots=2 * 80, response=64))
    objects = {name: (addr, size) for name, addr, size, _ in read_object(elf)[1] if size}
    for name, length in dma.items():
        base, size = objects[name]
        assert base % 4 == 0 and 0x840000 <= base < base + size <= bss_end, (name, hex(base))
        assert size == length, (name, size, length)
    print(f"{TARGET}: {len(image)} bytes, {free} bytes above BSS, {len(dma)} aligned DMA buffers")


if __name__ == "__main__":
    check()
