"""Check B80 wakeup code and state in the linked firmware."""

from struct import unpack_from

from match import BUILD, CHIP, ELF, TARGET, archive, read_object, sections


def check_sdk_helpers():
    # Only compare the shared PM routines before the board-specific wakeup code.
    sdk = dict(archive(CHIP / "drivers/lib/libdriver.a"))["pm.o"]

    def shared_code(obj):
        data, syms, relocs = read_object(obj)
        boundary, = [addr & ~1 for name, addr, _, _ in syms if name == "cpu_wakeup_init"]
        assert boundary > 0
        return (data[".ram_code"][:boundary], [r for r in relocs[".ram_code"] if r[0] < boundary],
                data[".text.clock_time"], data[".text.irq_disable"])

    assert shared_code((BUILD / "pm.o").read_bytes()) == shared_code(sdk)


def verify_pm():
    elf = ELF.read_bytes()
    rows = sections(elf)
    symbols = {name: (addr, size, sec) for name, addr, size, sec in read_object(elf)[1] if size}
    for name in ("pm_wait_bbpll_done", "crystal_manual_settle", "start_reboot",
                 "pm_wait_xtal_ready", "sleep_start", "pm_get_32k_tick", "cpu_set_32k_tick",
                 "cpu_wakeup_init", "cpu_sleep_wakeup_32k_rc", "pm_tim_recover_32k_rc", "irq_handler"):
        assert rows[symbols[name][2]][0] == ".ram_code", name

    for name, width, value in (
        ("g_pm_suspend_delay_us", "I", 200),
        ("g_pm_xtal_stable_suspend_nopnum", "I", 250),
        ("g_pm_xtal_stable_loopnum", "I", 10),
        ("g_pm_suspend_power_cfg", "B", 0x83),
        ("tl_24mrc_cal", "B", 0x80),
    ):
        addr, _, sec = symbols[name]
        section, base, data, _ = rows[sec]
        assert section == ".retention_data", name
        assert unpack_from("<" + width, data, addr - base) == (value,), name
    assert ("cpu_set_gpio_wakeup" in symbols) == (TARGET == "controller")
    print(f"{TARGET} wakeup code in RAM and retention defaults verified")


if __name__ == "__main__":
    check_sdk_helpers()
    verify_pm()
