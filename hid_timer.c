/* Desktop HID report packing and the three auxiliary USB IN endpoints. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"

extern void queue_reset(Queue *q);
#include "desktop.h"
FN(other_timer)
void other_timer(void)
{
    if (desktop_active != PATH_DIRECT_USB)
        return;
    if (!desktop_empty(&held) && SYSTEM_TICK - last_desktop_tick > TICKS_MS(200)) {
        clear_desktop(&held);
        stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
    }
    if (!desktop_pending)
        return;
    int pos = next_desktop;
    for (u8 i = 0; i < 4; i++, pos++) {
        u8 index = pos & 3;
        u8 group = masks[index];
        if (!(desktop_pending & group))
            continue;
        int ok;
        switch (index) {
            case 1: {
                u8 keys[6] = {0};
                keys[0] = desktop_data.key[0];
                keys[1] = desktop_data.key[1];
                keys[2] = desktop_data.key[2];
                ok = send_keyboard(desktop_data.mods, keys);
                break;
            }
            case 2:
                ok = send_consumer(desktop_data.consumer);
                break;
            case 3:
                ok = send_system(desktop_data.system);
                break;
            case 0:
                if (!send_mouse(desktop_data.mouse, desktop_data.dx, desktop_data.dy, wheel))
                    return;
                wheel = 0;
                ok = 1;
                break;
        }
        if (!ok)
            return;
        desktop_pending &= ~group;
        next_desktop = (index + 1) & 3;
        record_desktop(index, &desktop_data, &last_sent);
        return;
    }
}
