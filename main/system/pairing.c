#include "pairing.h"
#include "settings.h"
#include "status.h"
#include "storage/records.h"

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
            return 0xff;
    }
}

static int uninitialized(uint8_t value)
{
    return value == 0 || value == 0xff;
}

void init_pairing(void)
{
    set_link_mode(settings()->mode);
    {
        GlobalConfig config = settings()->global;
        uint8_t changed = 0;
        for (unsigned i = 0; i < sizeof(config.pairing); ++i) {
            if (uninitialized(config.pairing[i])) {
                config.pairing[i] = PAIR_REQUESTED;
                changed = 1;
            }
        }
        if (changed)
            update_record(KEY_GLOBAL, &config, sizeof(config), 0);
    }
    set_transport(TRANSPORT_WIRELESS);
    set_link(LINK_SEARCHING);
}

uint8_t mode_pairing(uint8_t mode)
{
    uint8_t slot = pairing_slot(mode);
    if (slot == 0xff)
        return PAIRED;
    uint8_t value = settings()->global.pairing[slot];
    return uninitialized(value) ? PAIR_REQUESTED : value;
}

void mark_paired(void)
{
    uint8_t slot = pairing_slot(link_state()->mode);
    if (slot == 0xff)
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
    if (slot == 0xff)
        return;
    GlobalConfig config = settings()->global;
    config.pairing[slot] = PAIR_REQUESTED;
    update_record(KEY_GLOBAL, &config, sizeof(config), 0);
}

void reset_current_pairing(void)
{
    reset_mode_pairing(link_state()->mode);
}

void apply_pairing(uint8_t transport, uint8_t state)
{
    if (transport > TRANSPORT_INJECTED || state > 3)
        return;
    if (!transport) {
        uint8_t mode = link_state()->mode;
        if (mode >= CONNECTION_DONGLE && mode <= CONNECTION_BLUETOOTH_ALIAS)
            state = LINK_CONNECTED;
    }
    set_transport(transport);
    set_link(state);
}

uint32_t battery_status(void)
{
    const LinkState *s = link_state();
    return (uint8_t)((s->percent & 15) | (s->battery_low << 4));
}
