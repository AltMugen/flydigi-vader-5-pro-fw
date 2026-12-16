"""Check B80 wakeup code and state in the linked firmware."""

from struct import pack, unpack_from

from unicorn.arm_const import (
    UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP,
)

from match import BUILD, CHIP, ELF, TARGET, archive, read_object, sections
from tc32 import END, IO, RAM, RAM_SIZE, Routine, firmware, initial_ram, symbols, u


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
    objects = {name: (addr, size, sec) for name, addr, size, sec in read_object(elf)[1] if size}
    for name in ("pm_wait_bbpll_done", "crystal_manual_settle", "start_reboot",
                 "pm_wait_xtal_ready", "sleep_start", "pm_get_32k_tick", "cpu_set_32k_tick",
                 "cpu_wakeup_init", "cpu_sleep_wakeup_32k_rc", "pm_tim_recover_32k_rc", "irq_handler"):
        assert rows[objects[name][2]][0] == ".ram_code", name

    for name, width, value in (
        ("g_pm_suspend_delay_us", "I", 200),
        ("g_pm_xtal_stable_suspend_nopnum", "I", 250),
        ("g_pm_xtal_stable_loopnum", "I", 10),
        ("g_pm_suspend_power_cfg", "B", 0x83),
        ("tl_24mrc_cal", "B", 0x80),
    ):
        addr, _, sec = objects[name]
        section, base, data, _ = rows[sec]
        assert section == ".retention_data", name
        assert unpack_from("<" + width, data, addr - base) == (value,), name
    assert ("cpu_set_gpio_wakeup" in objects) == (TARGET == "controller")
    print(f"{TARGET} wakeup code in RAM and retention defaults verified")


class ColdBoot(Routine):
    """Run main through the F5 wakeup path until calibration or a reboot request."""

    def __init__(self):
        super().__init__(firmware(), symbols["main"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.hooks = {symbols[name]: name for name in (
            "analog_read", "analog_write", "pm_wait_xtal_ready", "pm_wait_bbpll_done",
            "rc_32k_cal", "otp_set_active_mode", "otp_read", "otp_set_deep_standby_mode",
            "user_read_flash_value_calib",
        )}

    def code(self, c, pc, n, arg):
        name = self.hooks.get(pc)
        if name is None:
            return super().code(c, pc, n, arg)
        if name == "user_read_flash_value_calib":
            self.events.append("calibration")
            c.emu_stop()
            return
        if name == "analog_read":
            c.reg_write(UC_ARM_REG_R0, 0)  # Power-on, no retained state
        if name.startswith("otp_"):
            self.events.append(name)
        if name == "otp_read":
            assert c.reg_read(UC_ARM_REG_R0) == 0x3fb4 and c.reg_read(UC_ARM_REG_R1) == 1
            c.mem_write(c.reg_read(UC_ARM_REG_R2), pack("<I", self.word))
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def store(self, c, mode, a, n, v, arg):
        if a == IO + 0x6f and n == 1 and v == 0x20:  # FLD_PWDN_CTRL_REBOOT
            self.events.append("reboot")
            c.emu_stop()

    def check(self, word, outcome):
        self.word, self.events = word, []
        self.visited = set()
        self.c.mem_write(RAM, bytes(initial_ram()))
        self.c.mem_write(IO, bytes(0x2000))
        self.c.reg_write(UC_ARM_REG_SP, RAM + RAM_SIZE)
        self.c.emu_start(self.start | 1, END, count=5000)
        assert symbols["cpu_wakeup_init"] in self.visited
        assert self.events == [
            "otp_set_active_mode", "otp_read", "otp_set_deep_standby_mode", outcome
        ], (hex(word), self.events)


if __name__ == "__main__":
    check_sdk_helpers()
    verify_pm()
    boot = ColdBoot()
    boot.check(0x10000000, "calibration")
    boot.check(0xffffffff, "calibration")
    boot.check(0x10000001, "reboot")
    print(f"{TARGET} cold boot checked with programmed, erased and unexpected OTP words")
