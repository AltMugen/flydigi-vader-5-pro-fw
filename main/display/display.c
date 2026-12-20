#include "display/display.h"
#include "display/icons.h"
#include "protocol/board.h"
#include "protocol/companion.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

/* The statics below are still separate variables, in this order: the
 * emulator tests find them by name, and some by the bytes that follow them. */

/* What the board was last told to show. The mode is the one asked for by
 * set_display() or force_display(); previous is what the board accepted,
 * display_valid says that it still holds, and sequence counts the frames the
 * board accepted. */
static uint8_t display_mode = DISPLAY_PROFILE;
static uint8_t display_set, forced;
static uint32_t sequence;
static BoardDisplay previous;
static uint8_t display_valid;

/* What the icons are drawn from besides the device status. The companion's
 * mode and power are read here, so that compose_display() reads nothing. */
static IconContext icon_context(void)
{
    return (IconContext){
        .mode = display_set ? display_mode : DISPLAY_PROFILE,
        .forced_transition = display_set && forced && display_mode == DISPLAY_TRANSITION,
        .companion_mode = companion_mode(),
        .companion_power = companion_power(),
    };
}

uint8_t board_indicator(void)
{
    IconContext context = icon_context();
    return icons_indicator(device_status(), &context);
}

void update_display(uint8_t force)
{
    IconContext context = icon_context();
    BoardDisplay state = compose_display(device_status(), &context);
    if (!force && display_valid && memcmp(&state, &previous, sizeof state) == 0)
        return;
    if (board_display(&state)) {
        previous = state;
        display_valid = 1;
        ++sequence;
    }
}

/* A forced DISPLAY_TRANSITION also keeps the board's indicator on, see
 * icons_indicator(). */
static void request_display(uint8_t mode, bool force)
{
    if (mode > DISPLAY_CALIBRATION)
        return;
    display_mode = mode;
    display_set = 1;
    forced = force;
}

void set_display(uint8_t mode)
{
    request_display(mode, false);
}

void force_display(uint8_t mode)
{
    request_display(mode, true);
}

void display_invalidate(void)
{
    display_valid = 0;
}

uint32_t start_display(uint8_t mode)
{
    force_display(mode);
    display_valid = 0;
    return sequence;
}

int display_ready(uint8_t mode, uint32_t before)
{
    return mode <= DISPLAY_CALIBRATION && display_valid && previous.mode == mode &&
           sequence != before;
}
