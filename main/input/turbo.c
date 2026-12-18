#include <string.h>
#include "shortcuts.h"
#include "protocol/log.h"
#include "system/settings.h"

extern const char log_turbo_blocked[];
extern const char log_turbo_change[];

void toggle_turbo(uint8_t button)
{
    if (!settings()->global.local_mapping) {
        trace_log(log_turbo_blocked);
        return;
    }
    uint8_t source = shortcut_button(button);
    if (source > 21)
        return;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = 2;
    edit.slot = settings()->slot;
    edit.source = source;
    edit.target = source;
    trace_log(log_turbo_change, edit.slot, source);
    request_edit(&edit);
}

void toggle_turbo_thr(void)        { toggle_turbo(GP_THR); }
void toggle_turbo_thl(void)        { toggle_turbo(GP_THL); }
void toggle_turbo_rt(void)         { toggle_turbo(GP_RT); }
void toggle_turbo_lt(void)         { toggle_turbo(GP_LT); }
void toggle_turbo_rb(void)         { toggle_turbo(GP_RB); }
void toggle_turbo_lb(void)         { toggle_turbo(GP_LB); }
void toggle_turbo_y(void)          { toggle_turbo(GP_Y); }
void toggle_turbo_x(void)          { toggle_turbo(GP_X); }
void toggle_turbo_b(void)          { toggle_turbo(GP_B); }
void toggle_turbo_a(void)          { toggle_turbo(GP_A); }
void toggle_turbo_dpad_left(void)  { toggle_turbo(GP_DPAD_LEFT); }
void toggle_turbo_dpad_down(void)  { toggle_turbo(GP_DPAD_DOWN); }
void toggle_turbo_dpad_right(void) { toggle_turbo(GP_DPAD_RIGHT); }
void toggle_turbo_dpad_up(void)    { toggle_turbo(GP_DPAD_UP); }

void toggle_extra_turbo(uint8_t button)
{
    if (!settings()->global.local_mapping) {
        trace_log(log_turbo_blocked);
        return;
    }
    uint8_t source = shortcut_button(button);
    if (source < 14 || source > 21)
        return;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = 2;
    edit.slot = settings()->slot;
    edit.source = source;
    edit.target = 0;
    trace_log(log_turbo_change, edit.slot, source);
    request_edit(&edit);
}

void toggle_turbo_m6(void) { toggle_extra_turbo(GP_M6); }
void toggle_turbo_m5(void) { toggle_extra_turbo(GP_M5); }
void toggle_turbo_m4(void) { toggle_extra_turbo(GP_M4); }
void toggle_turbo_m3(void) { toggle_extra_turbo(GP_M3); }
void toggle_turbo_m2(void) { toggle_extra_turbo(GP_M2); }
void toggle_turbo_m1(void) { toggle_extra_turbo(GP_M1); }
void toggle_turbo_z(void)  { toggle_extra_turbo(GP_Z); }
void toggle_turbo_c(void)  { toggle_extra_turbo(GP_C); }
