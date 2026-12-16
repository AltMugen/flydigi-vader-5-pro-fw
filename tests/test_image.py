"""Check the ELF load image, OTA header, CRC and B80 memory constraints."""

from match import ELF, TARGET, package, payload, read_object, sections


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
    rows = sections(elf)
    version, = [data for name, _, data, _ in rows if name == ".sdk_version"]
    assert version.startswith(b"$$$B85m_driver_sdk_B80_S2_V1.6.0$$$"), "expected B80 SDK 1.6.0"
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
