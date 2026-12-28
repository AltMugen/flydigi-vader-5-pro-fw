"""Private HCFG/DBCF/RBCF upload lifetime over actual profile selection/reset.

Uses the stock-app regression's EasyFlash fixture and real A2/AF/ABIs;
no physical device or actual flash writes. Both old and new clients can
reason about explicit refusal rather than a misleading matching commit digest.
"""

import pytest
from test_command import exchange
from test_dynamic_lighting import read_block
from test_stock_app_compat import flash, begin, commit, config, metadata, save, slot, tick

HCFG, DBCF, RBCF = 12, 13, 14


def debounce(enabled, status=0):
    return b"DBCF\x01" + bytes([enabled, status, 0])


def rebound(enabled, status=0):
    return b"RBCF\x01" + bytes([enabled, status, 0])


def stale(fw, target):
    result = commit(fw, target)
    assert result[0] == 2 and result[1] != 0, result.hex()
    assert result[4:10] != metadata(target), result.hex()
    assert result[4:10] == bytes(6), result.hex()


def expect(fw, haptic, enabled, status=0):
    assert read_block(fw, HCFG)[1] == config(haptic)
    assert read_block(fw, DBCF)[1] == debounce(enabled, status)


@pytest.mark.parametrize("kind,restore", [(kind, restore) for kind in (HCFG, DBCF, RBCF) for restore in (False, True)])
def test_private_stale_selection(fw, flash, kind, restore):
    expect(fw, 0, 1)
    target = config(3) if kind == HCFG else (debounce(0) if kind == DBCF else rebound(0))
    begin(fw, kind, target)
    slot(fw, 1)
    if restore:
        slot(fw, 0)
    stale(fw, target)
    save(fw)
    expect(fw, 0, 1)
    assert not any(k.startswith(b"f5.hcfg.") or k in (b"f5.dbcf", b"f5.rbcf") for k in flash)


@pytest.mark.parametrize("kind,reset", [(kind, reset) for kind in (HCFG, DBCF, RBCF) for reset in (0, 0x80)])
def test_private_stale_reset(fw, flash, kind, reset):
    target = config(3) if kind == HCFG else (debounce(0) if kind == DBCF else rebound(0))
    begin(fw, kind, target)
    assert exchange(fw, 0xaf, bytes([reset]))[2] == 0
    tick(fw)
    stale(fw, target)
    save(fw)
    expect(fw, 0, 1)
    assert not any(k.startswith(b"f5.hcfg.") or k in (b"f5.dbcf", b"f5.rbcf") for k in flash)


def test_private_normal_and_committed_global_policy(fw, flash):
    # Normal HCFG remains synchronously persisted in active profile.
    begin(fw, HCFG, config(3)); assert commit(fw, config(3))[:2] == b"\2\0"
    assert flash[b"f5.hcfg.0"][:8] == config(3)
    expect(fw, 3, 1)
    # A fully accepted DBCF update is global, not scoped to slot 0. A new
    # slot selection may occur before the settings worker writes it; the
    # accepted global policy must survive that change.
    begin(fw, DBCF, debounce(0)); assert commit(fw, debounce(0))[:2] == b"\2\0"
    assert b"f5.dbcf" not in flash
    expect(fw, 3, 1, 1)
    slot(fw, 1)
    expect(fw, 0, 0)
    assert flash[b"f5.dbcf"][:8] == debounce(0)
    begin(fw, HCFG, config(1)); assert commit(fw, config(1))[:2] == b"\2\0"
    assert flash[b"f5.hcfg.1"][:8] == config(1)
    slot(fw, 0)
    expect(fw, 3, 0)
    # Explicit profile reset leaves global DBCF intact; global reset wins over
    # a pending DBCF write, but does not touch HCFG profile storage.
    assert exchange(fw, 0xaf, b"\0")[2] == 0; tick(fw)
    expect(fw, 0, 0)
    assert flash[b"f5.hcfg.1"][:8] == config(1)
    begin(fw, DBCF, debounce(1)); assert commit(fw, debounce(1))[:2] == b"\2\0"
    expect(fw, 0, 0, 1)
    assert exchange(fw, 0xaf, b"\x80")[2] == 0; tick(fw)
    expect(fw, 0, 1)
    assert flash[b"f5.dbcf"][:8] == debounce(1)
    assert flash[b"f5.hcfg.1"][:8] == config(1)
    save(fw)
    slot(fw, 1)
    expect(fw, 1, 1)

def test_rebound_independent_from_jitter_hcfg_and_resets(fw, flash):
    def read(record, value):
        assert read_block(fw, record)[1] == value

    def apply(record, value):
        begin(fw, record, value)
        assert commit(fw, value)[:2] == b"\2\0"

    read(RBCF, rebound(1))
    read(DBCF, debounce(1))
    assert b"f5.rbcf" not in flash
    # Both global records may be queued independently, without aliasing the
    # HCFG slot record or the other pending private configuration.
    apply(RBCF, rebound(0))
    apply(DBCF, debounce(0))
    apply(HCFG, config(3))
    read(RBCF, rebound(1, 1))
    read(DBCF, debounce(1, 1))
    read(HCFG, config(3))
    assert b"f5.rbcf" not in flash and b"f5.dbcf" not in flash
    tick(fw)
    read(RBCF, rebound(0)); read(DBCF, debounce(0))
    assert flash[b"f5.rbcf"][:8] == rebound(0)
    assert flash[b"f5.dbcf"][:8] == debounce(0)
    # Opposite state proven independent after save and slot reload.
    apply(DBCF, debounce(1)); tick(fw)
    slot(fw, 1)
    read(RBCF, rebound(0)); read(DBCF, debounce(1)); read(HCFG, config(0))
    apply(HCFG, config(1))
    slot(fw, 0)
    assert exchange(fw, 0xaf, b"\0")[2] == 0; tick(fw)
    read(RBCF, rebound(0)); read(DBCF, debounce(1)); read(HCFG, config(0))
    # Global reset must cancel pending off, restoring both filters.
    apply(RBCF, rebound(1)); tick(fw)
    apply(RBCF, rebound(0))
    apply(DBCF, debounce(0))
    read(RBCF, rebound(1, 1)); read(DBCF, debounce(1, 1))
    assert exchange(fw, 0xaf, b"\x80")[2] == 0; tick(fw)
    read(RBCF, rebound(1)); read(DBCF, debounce(1)); read(HCFG, config(0))
    assert flash[b"f5.rbcf"][:8] == rebound(1)
    assert flash[b"f5.dbcf"][:8] == debounce(1)
    assert flash[b"f5.hcfg.1"][:8] == config(1)
    # A new private transaction supersedes the older one.
    begin(fw, RBCF, rebound(0))
    begin(fw, DBCF, debounce(0))
    assert commit(fw, rebound(0))[1] != 0
    tick(fw)
    read(RBCF, rebound(1)); read(DBCF, debounce(1))
