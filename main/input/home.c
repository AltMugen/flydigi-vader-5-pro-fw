#include "protocol/log.h"
#include "system/events.h"
#include "system/status.h"

void request_sleep(void);
int can_send_menu_home(uint8_t mode, uint8_t transport, uint8_t link);
void signal_menu_home(void);

void reserved_shortcut(void)
{
}

void menu_home(void)
{
    uint8_t mode = link_state()->mode;
    uint8_t transport = link_state()->transport;
    uint8_t link = link_state()->link;
    if (can_send_menu_home(mode, transport, link))
        signal_menu_home();
}

void home_sleep(void)
{
    trace_log("[COMBO] HOME sleep\r\n");
    request_sleep();
}

void home_long(void)
{
    trace_log("[COMBO] HOME long press\r\n");
    record_event(1, 2, 0);
    record_event(15, 0, 0);
}

void home_short(void)
{
    trace_log("[COMBO] HOME short press\r\n");
    record_event(1, 1, 0);
    record_event(16, 0, 0);
}
