/* Service one pending HID report at a time and release inactive groups. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "desktop.h"

void other_timer(void)
{
    if (desktop_active != PATH_DIRECT_USB)
        return;
    if (!desktop_empty(&held.state) && SYSTEM_TICK - last_desktop_tick > TICKS_MS(200)) {
        clear_desktop(&held.state);
        stage_desktop(&held.state, &last_sent, &desktop_data.report, &desktop_pending.groups);
    }
    if (!desktop_pending.groups)
        return;
    int pos = next_desktop;
    for (u8 i = 0; i < 4; i++, pos++) {
        u8 index = pos & 3;
        u8 group = masks[index];
        if (!(desktop_pending.groups & group))
            continue;
        int ok;
        switch (index) {
            case 1: {
                u8 keys[6] = {0};
                keys[0] = desktop_data.report.key[0];
                keys[1] = desktop_data.report.key[1];
                keys[2] = desktop_data.report.key[2];
                ok = send_keyboard(desktop_data.report.mods, keys);
                break;
            }
            case 2:
                ok = send_consumer(desktop_data.report.consumer);
                break;
            case 3:
                ok = send_system(desktop_data.report.system);
                break;
            case 0:
                if (!send_mouse(desktop_data.report.mouse, desktop_data.report.dx,
                                desktop_data.report.dy, wheel))
                    return;
                wheel = 0;
                ok = 1;
                break;
        }
        if (!ok)
            return;
        desktop_pending.groups &= ~group;
        next_desktop = (index + 1) & 3;
        record_desktop(index, &desktop_data.report, &last_sent);
        return;
    }
}
