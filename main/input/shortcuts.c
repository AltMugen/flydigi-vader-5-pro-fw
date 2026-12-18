#include <stdint.h>
#include "buttons.h"

typedef struct {
    uint8_t buttons[3];
    uint8_t count;
    uint32_t min_ms, max_ms;
    enum { SHORT_PRESS = 1, LONG_PRESS } trigger;
    void (*action)(void);
} Shortcut;

#define TAP 2, 400, SHORT_PRESS
#define HOLD(ms) ms, UINT32_MAX, LONG_PRESS

void request_factory_reset(void);
void clear_pairing(void);
void mode_up(void);
void mode_left(void);
void mode_right(void);
void start_calibration(void);
void finish_calibration(void);
void request_test_1(void);
void request_test_0(void);
void reserved_shortcut(void);
void request_test_2(void);
void slot_a(void);
void slot_b(void);
void slot_x(void);
void slot_y(void);
void toggle_turbo_c(void);
void toggle_turbo_z(void);
void toggle_turbo_m1(void);
void toggle_turbo_m2(void);
void toggle_turbo_m3(void);
void toggle_turbo_m4(void);
void toggle_turbo_m5(void);
void toggle_turbo_m6(void);
void toggle_turbo_dpad_up(void);
void toggle_turbo_dpad_right(void);
void toggle_turbo_dpad_down(void);
void toggle_turbo_dpad_left(void);
void toggle_turbo_a(void);
void toggle_turbo_b(void);
void toggle_turbo_x(void);
void toggle_turbo_y(void);
void toggle_turbo_lb(void);
void toggle_turbo_rb(void);
void toggle_turbo_lt(void);
void toggle_turbo_rt(void);
void toggle_turbo_thl(void);
void toggle_turbo_thr(void);
void home_short(void);
void home_long(void);
void home_sleep(void);
void menu_home(void);

const Shortcut shortcuts[] = {
    {{GP_SELECT, GP_START, GP_MENU}, 3, HOLD(5000), request_factory_reset},
    {{GP_MENU, GP_HOME}, 2, HOLD(3000), clear_pairing},
    {{GP_MENU, GP_DPAD_UP}, 2, HOLD(3000), mode_up},
    {{GP_MENU, GP_DPAD_LEFT}, 2, HOLD(3000), mode_left},
    {{GP_MENU, GP_DPAD_RIGHT}, 2, HOLD(3000), mode_right},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, HOLD(3000), start_calibration},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, TAP, finish_calibration},
    {{GP_LB, GP_START, GP_DPAD_DOWN}, 3, HOLD(3000), request_test_1},
    {{GP_LB, GP_START, GP_DPAD_RIGHT}, 3, HOLD(3000), request_test_0},
    {{GP_LB, GP_START, GP_DPAD_LEFT}, 3, HOLD(3000), reserved_shortcut},
    {{GP_LB, GP_RB, GP_START}, 3, HOLD(3000), request_test_2},
    {{GP_MENU, GP_A}, 2, TAP, slot_a},
    {{GP_MENU, GP_B}, 2, TAP, slot_b},
    {{GP_MENU, GP_X}, 2, TAP, slot_x},
    {{GP_MENU, GP_Y}, 2, TAP, slot_y},
    {{GP_MODE, GP_C}, 2, TAP, toggle_turbo_c},
    {{GP_MODE, GP_Z}, 2, TAP, toggle_turbo_z},
    {{GP_MODE, GP_M1}, 2, TAP, toggle_turbo_m1},
    {{GP_MODE, GP_M2}, 2, TAP, toggle_turbo_m2},
    {{GP_MODE, GP_M3}, 2, TAP, toggle_turbo_m3},
    {{GP_MODE, GP_M4}, 2, TAP, toggle_turbo_m4},
    {{GP_MODE, GP_M5}, 2, TAP, toggle_turbo_m5},
    {{GP_MODE, GP_M6}, 2, TAP, toggle_turbo_m6},
    {{GP_MODE, GP_DPAD_UP}, 2, TAP, toggle_turbo_dpad_up},
    {{GP_MODE, GP_DPAD_RIGHT}, 2, TAP, toggle_turbo_dpad_right},
    {{GP_MODE, GP_DPAD_DOWN}, 2, TAP, toggle_turbo_dpad_down},
    {{GP_MODE, GP_DPAD_LEFT}, 2, TAP, toggle_turbo_dpad_left},
    {{GP_MODE, GP_A}, 2, TAP, toggle_turbo_a},
    {{GP_MODE, GP_B}, 2, TAP, toggle_turbo_b},
    {{GP_MODE, GP_X}, 2, TAP, toggle_turbo_x},
    {{GP_MODE, GP_Y}, 2, TAP, toggle_turbo_y},
    {{GP_MODE, GP_LB}, 2, TAP, toggle_turbo_lb},
    {{GP_MODE, GP_RB}, 2, TAP, toggle_turbo_rb},
    {{GP_MODE, GP_LT}, 2, TAP, toggle_turbo_lt},
    {{GP_MODE, GP_RT}, 2, TAP, toggle_turbo_rt},
    {{GP_MODE, GP_THL}, 2, TAP, toggle_turbo_thl},
    {{GP_MODE, GP_THR}, 2, TAP, toggle_turbo_thr},
    {{GP_HOME}, 1, TAP, home_short},
    {{GP_HOME}, 1, HOLD(2000), home_long},
    {{GP_HOME}, 1, HOLD(5000), home_sleep},
    {{GP_MENU, GP_HOME}, 2, TAP, menu_home},
};
