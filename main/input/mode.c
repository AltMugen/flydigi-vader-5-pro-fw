#include "system/status.h"
#include "shortcuts.h"

uint8_t shortcut_mode(uint8_t direction, uint8_t selector, uint8_t transport)
{
    if (selector != SWITCH_AT_BLUETOOTH || transport == TRANSPORT_CABLE)
        return 0;
    if (direction == 0)
        return CONNECTION_FLASHPLAY;
    return direction == 2 ? CONNECTION_BLUETOOTH : 0;
}

int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link)
{
    if (link != LINK_CONNECTED)
        return 0;
    if (transport == TRANSPORT_CABLE)
        return mode >= CONNECTION_DONGLE && mode <= CONNECTION_BLUETOOTH_ALIAS;
    return mode == CONNECTION_DONGLE && transport == TRANSPORT_WIRELESS;
}
