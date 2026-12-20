#include "shortcut_actions.h"
#include "pairing.h"
#include "power.h"
#include "settings.h"
#include "sleep.h"
#include "status.h"
#include "haptics/pulse.h"
#include "input/calibration.h"
#include "input/shortcuts.h"
#include "lighting/display.h"
#include "protocol/log.h"
#include "protocol/signals.h"
#include <stdbool.h>
#include <string.h>

/* What the controller does about each chord that input/shortcuts.c
 * recognises. */

static uint8_t mode_switch;
static uint8_t reset_pending;
static uint16_t reset_delay;

static void menu_home(void)
{
    uint8_t mode = link_state()->mode;
    uint8_t transport = link_state()->transport;
    uint8_t link = link_state()->link;
    if (can_send_menu_home(mode, transport, link))
        signal_menu_home();
}

static void toggle_turbo(uint8_t button, bool extra)
{
    if (!settings()->global.local_mapping) {
        trace_log("mbx Co Turbo blocked (local_map off)");
        return;
    }
    uint8_t source = shortcut_button(button);
    bool valid = extra ? source >= STANDARD_KEYS && source < LOCAL_KEYS : source < LOCAL_KEYS;
    if (!valid)
        return;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = LOCAL_EDIT_TURBO;
    edit.slot = settings()->slot;
    edit.source = source;
    edit.target = extra ? 0 : source;
    trace_log("mbx Co Turbo s%u b%u", edit.slot, source);
    request_edit(&edit);
}

static void select_mode(uint8_t direction)
{
    uint8_t mode = shortcut_mode(direction, mode_switch, link_state()->transport);
    if (mode && mode != link_state()->mode)
        request_mode(mode);
}

static inline uint8_t pairing_target(void)
{
    uint8_t mode = link_state()->mode;
    if (mode_switch == SWITCH_AT_BLUETOOTH)
        return mode == CONNECTION_FLASHPLAY ? CONNECTION_FLASHPLAY : CONNECTION_BLUETOOTH;
    if (!on_dongle(mode) && link_state()->transport)
        return mode;
    return 0;
}

static void clear_pairing(void)
{
    uint8_t target = pairing_target();
    if (target) {
        reset_mode_pairing(target);
        if (target != link_state()->mode)
            request_mode(target);
        else
            show_pairing();
    } else if (on_dongle(link_state()->mode) || !link_state()->transport) {
        signal_pairing();
    } else {
        reset_current_pairing();
        restart_pairing();
    }
    queue_notice("PAIR_CLEARED");
}

/* The reset follows the pulse that announces it. */
static void request_factory_reset(void)
{
    trace_log("[COMBO] factory reset\r\n");
    if (reset_pending)
        return;
    Pulse pulse = {0, 64, 64, 200, 0, 1};
    play_pulse(pulse);
    reset_delay = 220;
    reset_pending = 1;
}

static void select_slot(uint8_t slot)
{
    if (!settings()->global.quick_switch)
        return;
    play_pulse((Pulse){.type = 3});
    request_slot(0, slot);
}

static void on_shortcut(const ShortcutEvent *event)
{
    static const char *const messages[] = {
        [SIMPLE_PRESS] = "mbx Co Simple %u",
        [SHORT_PRESS] = "mbx Co Short %u",
        [LONG_PRESS] = "mbx Co Trig %u",
    };
    trace_log(messages[event->trigger], event->index);

    switch (event->action) {
        case SHORTCUT_FACTORY_RESET:
            request_factory_reset();
            break;
        case SHORTCUT_CLEAR_PAIRING:
            clear_pairing();
            break;
        case SHORTCUT_MODE:
            select_mode(event->argument);
            break;
        case SHORTCUT_CALIBRATE:
            request_calibration();
            break;
        case SHORTCUT_END_CALIBRATION:
            request_calibration_end();
            break;
        case SHORTCUT_RADIO_UPDATE:
            request_service(SERVICE_RADIO_UPDATE);
            break;
        case SHORTCUT_MAIN_UPDATE:
            request_service(SERVICE_MAIN_UPDATE);
            break;
        case SHORTCUT_POWER_OFF:
            request_service(SERVICE_POWER_OFF);
            break;
        case SHORTCUT_SLOT:
            select_slot(event->argument);
            break;
        case SHORTCUT_TURBO:
            toggle_turbo(event->argument, false);
            break;
        case SHORTCUT_EXTRA_TURBO:
            toggle_turbo(event->argument, true);
            break;
        case SHORTCUT_HOME:
            trace_log("[COMBO] HOME short press\r\n");
            break;
        case SHORTCUT_HOME_LONG:
            trace_log("[COMBO] HOME long press\r\n");
            break;
        case SHORTCUT_HOME_SLEEP:
            trace_log("[COMBO] HOME sleep\r\n");
            request_sleep();
            break;
        case SHORTCUT_MENU_HOME:
            menu_home();
            break;
        default:
            break;
    }
}

void shortcuts_step(uint32_t elapsed, Inputs *inputs)
{
    if (reset_pending) {
        if (reset_delay > elapsed) {
            reset_delay -= elapsed;
        } else {
            reset_delay = 0;
            reset_pending = 0;
            request_reset(0xfd);
        }
    }
    bool valid = inputs && inputs->controls.buttons_valid;
    mode_switch = valid ? inputs->switches.mode : 0;
    shortcuts_update(elapsed, inputs, on_shortcut);
}
