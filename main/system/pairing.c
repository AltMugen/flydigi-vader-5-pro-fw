#include "system/pairing.h"
#include "system/settings.h"
#include "system/status.h"
#include "storage/records.h"

/* A mode that pairs has a place in GlobalConfig.pairing. */
enum { NO_PAIRING_SLOT = 0xff };

static uint8_t pairing_slot(uint8_t mode)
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
            update_record(KEY_GLOBAL, &config, sizeof(config), 0);
    }
    status_transport(TRANSPORT_WIRELESS);
    status_link(LINK_SEARCHING);
}

uint8_t mode_pairing(uint8_t mode)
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
        update_record(KEY_GLOBAL, &config, sizeof(config), 0);
    }
}

void reset_mode_pairing(uint8_t mode)
{
    uint8_t slot = pairing_slot(mode);
    if (slot == NO_PAIRING_SLOT)
        return;
    GlobalConfig config = settings()->global;
    config.pairing[slot] = PAIR_REQUESTED;
    update_record(KEY_GLOBAL, &config, sizeof(config), 0);
}

void reset_current_pairing(void)
{
    reset_mode_pairing(device_status()->mode);
}

void apply_pairing(uint8_t transport, uint8_t state)
{
    if (transport > TRANSPORT_INJECTED || state > 3)
        return;
    if (!transport) {
        uint8_t mode = device_status()->mode;
        if (mode >= CONNECTION_DONGLE && mode <= CONNECTION_BLUETOOTH_ALIAS)
            state = LINK_CONNECTED;
    }
    status_transport(transport);
    status_link(state);
}
