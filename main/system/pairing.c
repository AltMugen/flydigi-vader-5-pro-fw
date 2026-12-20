#include "system/pairing.h"
#include "system/live_records.h"
#include "system/settings.h"
#include "system/status.h"

/* A mode that pairs has a place in GlobalConfig.pairing. */
enum { NO_PAIRING_SLOT = 0xff };

static uint8_t pairing_slot(ConnectionMode mode)
{
    switch (mode) {
        case CONNECTION_BLUETOOTH:
            return 0;
        case CONNECTION_SWITCH:
            return 1;
        case CONNECTION_FLASHPLAY:
            return 2;
        default:
            return NO_PAIRING_SLOT;
    }
}

/* Flash that was never written, or was erased, holds neither state. */
static bool uninitialized(uint8_t value)
{
    return value == 0 || value == 0xff;
}

void init_pairing(void)
{
    status_mode(settings()->mode);
    {
        GlobalConfig config = settings()->global;
        bool changed = false;
        for (unsigned i = 0; i < sizeof(config.pairing); ++i) {
            if (uninitialized(config.pairing[i])) {
                config.pairing[i] = PAIR_REQUESTED;
                changed = true;
            }
        }
        if (changed)
            update_global(&config, SAVE_NOW);
    }
    status_transport(TRANSPORT_WIRELESS);
    status_link(LINK_SEARCHING);
}

PairingState mode_pairing(ConnectionMode mode)
{
    uint8_t slot = pairing_slot(mode);
    if (slot == NO_PAIRING_SLOT)
        return PAIRED;
    uint8_t value = settings()->global.pairing[slot];
    return uninitialized(value) ? PAIR_REQUESTED : value;
}

void mark_paired(void)
{
    uint8_t slot = pairing_slot(device_status()->mode);
    if (slot == NO_PAIRING_SLOT)
        return;
    GlobalConfig config = settings()->global;
    uint8_t value = config.pairing[slot];
    if (uninitialized(value) || value == PAIR_REQUESTED) {
        config.pairing[slot] = PAIRED;
        update_global(&config, SAVE_NOW);
    }
}

void reset_mode_pairing(ConnectionMode mode)
{
    uint8_t slot = pairing_slot(mode);
    if (slot == NO_PAIRING_SLOT)
        return;
    GlobalConfig config = settings()->global;
    config.pairing[slot] = PAIR_REQUESTED;
    update_global(&config, SAVE_NOW);
}

void reset_current_pairing(void)
{
    reset_mode_pairing(device_status()->mode);
}

void apply_pairing(Transport transport, LinkStatus link)
{
    if (transport > TRANSPORT_INJECTED || link > LINK_LAST)
        return;
    if (transport == TRANSPORT_CABLE) {
        ConnectionMode mode = device_status()->mode;
        if (mode >= CONNECTION_DONGLE && mode <= CONNECTION_BLUETOOTH_ALIAS)
            link = LINK_CONNECTED;
    }
    status_transport(transport);
    status_link(link);
}
