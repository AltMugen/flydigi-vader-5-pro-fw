#include "display/display.h"
#include "display/board_client.h"
#include "display/icons.h"
#include "system/companion_power.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

static DisplayState display = {.mode = DISPLAY_PROFILE};

/* What the icons are drawn from besides the device status. The companion's
 * mode and power are read here, so that compose_display() reads nothing. */
static IconContext icon_context(void)
{
    return (IconContext){
        .mode = display.set ? display.mode : DISPLAY_PROFILE,
        .forced_transition = display.set && display.forced && display.mode == DISPLAY_TRANSITION,
        .companion_mode = companion_mode(),
        .companion_power = companion_power(),
    };
}

bool board_indicator(void)
{
    IconContext context = icon_context();
    return icons_indicator(device_status(), &context);
}

void update_display(bool force)
{
    IconContext context = icon_context();
    BoardDisplay state = compose_display(device_status(), &context);
    if (!force && display.valid && memcmp(&state, &display.previous, sizeof state) == 0)
        return;
    if (board_display(&state)) {
        display.previous = state;
        display.valid = true;
        ++display.sequence;
    }
}

/* A forced DISPLAY_TRANSITION also keeps the board's indicator on, see
 * icons_indicator(). */
static void request_display(DisplayMode mode, bool force)
{
    if (mode > DISPLAY_CALIBRATION)
        return;
    display.mode = mode;
    display.set = true;
    display.forced = force;
}

void set_display(DisplayMode mode)
{
    request_display(mode, false);
}

void force_display(DisplayMode mode)
{
    request_display(mode, true);
}

void display_invalidate(void)
{
    display.valid = false;
}

uint32_t start_display(DisplayMode mode)
{
    force_display(mode);
    display.valid = false;
    return display.sequence;
}

bool display_ready(DisplayMode mode, uint32_t before)
{
    return mode <= DISPLAY_CALIBRATION && display.valid && display.previous.mode == mode &&
           display.sequence != before;
}
