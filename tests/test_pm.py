"""Check the B80 power-management reconstruction against the untouched SDK archive."""

from match import BUILD, CHIP, ELF, TARGET, archive, linked_sections, read_object


def verify_pm():
    sdk = dict(archive(CHIP / "drivers/lib/libdriver.a"))
    ref, syms, ref_rel = read_object(sdk["pm.o"])
    actual, built_syms, actual_rel = read_object((BUILD / "pm.o").read_bytes())
    # Compare up to the first SDK function replaced by the F5 wakeup path.
    (boundary,) = [addr & ~1 for label, addr, _, _ in syms if label == "cpu_wakeup_init"]
    if boundary != 792:
        raise AssertionError("unexpected B80 PM RAM layout")
    ((wake_start, wake_size),) = [
        (addr & ~1, size) for label, addr, size, _ in built_syms if label == "cpu_wakeup_init"
    ]
    if wake_start != boundary or (wake_start + wake_size + 3) & ~3 != len(actual[".ram_code"]):
        raise AssertionError("expected the F5 wakeup code at the end of the B80 PM section")
    used = [
        name
        for _, name, obj, _ in linked_sections(ELF.read_bytes(), ELF.with_suffix(".map"))
        if obj.endswith("libdriver.a(pm.o)")
    ]
    extra = [
        ".text.pm_set_wakeup_time_param",
        ".text.pm_set_xtal_stable_timer_param",
        ".text.bls_pm_registerFuncBeforeSuspend",
    ]
    checked = {}
    relocations = 0
    for sec in used + extra:
        n = boundary if sec == ".ram_code" else len(ref[sec])
        data = actual[sec][:n] if sec == ".ram_code" else actual[sec]
        if data != ref[sec][:n]:
            raise AssertionError(("different PM section", sec))
        expected = [r for r in ref_rel.get(sec, []) if r[0] < n]
        linked = actual_rel.get(sec, [])
        if sec == ".ram_code":
            linked = [r for r in linked if r[0] < wake_start]
        if linked != expected:
            raise AssertionError(("different PM relocations", sec))
        if sec in used:
            checked[sec] = len(data)
            relocations += len(linked)
    # Only the controller uses the GPIO wakeup path.
    expected = {"controller": (1252, 55), "dongle": (1136, 51)}
    if (sum(checked.values()), relocations) != expected[TARGET]:
        raise AssertionError(("unexpected B80 PM coverage", sum(checked.values()), relocations))
    print(
        "B80 PM:",
        sum(checked.values()),
        "linked bytes and",
        relocations,
        "relocations match SDK 1.5.0",
    )


if __name__ == "__main__":
    verify_pm()
