#include "shortcuts.h"
#include "calibration.h"
#include "haptics/pulse.h"
#include "protocol/log.h"
#include "system/settings.h"
#include "system/status.h"

int request_test(uint8_t test);
void signal_pairing(void);
void reset_mode_pairing(uint8_t mode);
void reset_current_pairing(void);
void restart_pairing(void);
void show_pairing(void);

uint8_t mode_switch;
uint8_t reset_pending;
uint16_t reset_delay;
extern const char notice_pair_cleared[];
extern const char log_factory_reset[];

void request_test_2(void) { request_test(2); }
void request_test_0(void) { request_test(0); }
void request_test_1(void) { request_test(1); }

void finish_calibration(void) { request_calibration_end(); }
void start_calibration(void)  { request_calibration(); }

void select_mode(uint8_t direction)
{
    uint8_t mode = shortcut_mode(direction, mode_switch, link_state()->transport);
    if (mode && mode != link_state()->mode)
        request_mode(mode);
}

void mode_right(void) { select_mode(2); }
void mode_left(void)  { select_mode(1); }
void mode_up(void)    { select_mode(0); }

static inline uint8_t pairing_target(void)
{
    uint8_t mode = link_state()->mode;
    if (mode_switch == 2)
        return mode == 6 ? 6 : 2;
    if (mode != 1 && mode != 3 && link_state()->transport)
        return mode;
    return 0;
}

void clear_pairing(void)
{
    uint8_t target = pairing_target();
    if (target) {
        reset_mode_pairing(target);
        if (target != link_state()->mode)
            request_mode(target);
        else
            show_pairing();
    } else if (link_state()->mode == 1 || link_state()->mode == 3 || !link_state()->transport) {
        signal_pairing();
    } else {
        reset_current_pairing();
        restart_pairing();
    }
    queue_notice(notice_pair_cleared);
}

void request_factory_reset(void)
{
    trace_log(log_factory_reset);
    if (reset_pending)
        return;
    Pulse pulse = {0, 64, 64, 200, 0, 1};
    play_pulse(pulse);
    reset_delay = 220;
    reset_pending = 1;
}

static inline int select_slot(uint8_t slot)
{
    if (!settings()->global.quick_switch)
        return -1;
    play_pulse((Pulse){.type = 3});
    request_slot(0, slot);
    return 0;
}

void slot_b(void) { select_slot(1); }
void slot_x(void) { select_slot(2); }
void slot_y(void) { select_slot(3); }
void slot_a(void) { select_slot(0); }
