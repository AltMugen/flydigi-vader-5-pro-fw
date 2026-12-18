#include "shortcuts.h"

uint8_t shortcut_mode(uint8_t direction, uint8_t selector, uint8_t transport)
{
    if (selector != 2 || !transport)
        return 0;
    if (direction == 0)
        return 6;
    return direction == 2 ? 2 : 0;
}

int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link)
{
    if (link != 1)
        return 0;
    if (!transport)
        return mode >= 1 && mode <= 4;
    return mode == 1 && transport == 1;
}
