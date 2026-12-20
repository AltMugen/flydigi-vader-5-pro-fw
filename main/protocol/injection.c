#include "protocol/injection.h"
#include "base/bytes.h"
#include "base/util.h"
#include "display/board_pairing.h"
#include "display/display.h"
#include "display/indication.h"
#include "haptics/profile.h"
#include "haptics/pulse.h"
#include "input/calibration.h"
#include "mapping/mapping.h"
#include "profile/current.h"
#include "protocol/command.h"
#include "protocol/keyboard.h"
#include "protocol/radio_commands.h"
#include "protocol/signals.h"
#include "protocol/trace.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

/* One call of an injection: the arguments that follow the operation, and
 * the room for an answer. */
typedef struct {
    const uint8_t *data;
    uint8_t size;
    uint8_t *out;
    uint8_t capacity;
    uint8_t *written; /* how much of out was filled; zero until a handler says otherwise */
} DiagnosticCall;

typedef uint8_t Injection(uint8_t op, const DiagnosticCall *call);

typedef struct {
    uint8_t id;
    Injection *run;
} InjectionGroup;

/* The groups of injections, named after the handler of each. */
enum {
    INJECT_PATCH = 0x01,       /* requests to the settings: slot, reset, mode, local edit */
    INJECT_STICK = 0x02,       /* overrides of the sampled battery and controls */
    INJECT_CALIBRATION = 0x03, /* start and end of the stick calibration */
    INJECT_MAPPING = 0x04,     /* mapping reload and version, keyboard and mouse state */
    INJECT_HAPTICS = 0x07,
    INJECT_EVENT = 0x08,   /* dry run and commands for the radio chip */
    INJECT_STATUS = 0x09,  /* what the display shows */
    INJECT_POWER = 0x0b,   /* reboot and battery percentage */
    INJECT_PAIRING = 0x0e, /* the pairing and connection signals */
    INJECT_MODE = 0x10     /* the pairing display and a pairing request */
};

/* The operations of each group, named for what they call. */

/* INJECT_MODE */
enum { OP_SHOW_PAIRING = 1, OP_REQUEST_PAIRING = 2 };

/* The largest radio and state that request_pairing() is given here. */
enum { LAST_PAIRING_RADIO = 2, LAST_PAIRING_STATE = 3 };

/* INJECT_EVENT. Operations 1 to 17 are in check_event(). */
enum { OP_DRY_RUN = 0x80, OP_RADIO_COMMAND = 0x81 };

/* INJECT_PAIRING */
enum { OP_SIGNAL_PAIRING = 1, OP_SIGNAL_CONNECTED = 2, OP_SIGNAL_CHECKED = 3 };

/* INJECT_HAPTICS */
enum { OP_REFRESH_HAPTICS = 1, OP_PLAY_PULSE = 2 };

/* What refresh_haptics() takes: one of three groups, or all of them. */
enum { FIRST_HAPTIC_GROUP = 1, LAST_HAPTIC_GROUP = 3, ALL_HAPTIC_GROUPS = 0xff };

/* INJECT_MAPPING */
enum { OP_RELOAD_MAPPING = 1, OP_MAPPING_VERSION = 2, OP_INJECT_KEYBOARD = 3 };

/* INJECT_CALIBRATION */
enum { OP_START_CALIBRATION = 1, OP_END_CALIBRATION = 2 };

/* INJECT_STICK */
enum { OP_OVERRIDE_BATTERY = 1, OP_OVERRIDE_CONTROLS = 2, OP_CLEAR_OVERRIDES = 3 };

/* INJECT_PATCH */
enum {
    OP_REQUEST_SLOT = 1,
    OP_REQUEST_RESET = 2,
    OP_SAVE_CALIBRATION = 3,
    OP_REQUEST_MODE = 4,
    OP_LOCAL_EDIT = 5
};

/* The largest source and targets of a local edit. */
enum { LAST_EDIT_SOURCE = 21, LAST_STICK_TARGET = 7, LAST_BUTTON_TARGET = 13 };

/* INJECT_POWER */
enum { OP_REBOOT = 1, OP_SET_PERCENT = 2 };

/* A larger injected battery level is cut to this one. */
enum { LAST_BATTERY_LEVEL = 10 };

/* INJECT_STATUS */
enum {
    OP_INDICATE_SCAN = 1,
    OP_INDICATE_PAIRING,
    OP_INDICATE_DISCONNECTED,
    OP_INDICATE_CONNECTED,
    OP_POST_LINK_READY,
    OP_INDICATE_LINK,
    OP_REFRESH_INDICATION,
    OP_CLEAR_INDICATION,
    OP_SHOW_OFF,
    OP_SHOW_TRANSITION,
    OP_SHOW_PROFILE,
    OP_SHOW_DOCK,
    OP_SHOW_CALIBRATION
};

/* What status_extra() is given. The meaning of the values is not known; they
 * are named for the indication each is set with. */
enum { EXTRA_DISCONNECTED = 0, EXTRA_CONNECTED = 1, EXTRA_SCAN = 2, EXTRA_PAIRING = 4 };

static uint8_t inject_mode(uint8_t op, const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    switch (op) {
        case OP_SHOW_PAIRING:
            request_pairing_display();
            return 0;
        case OP_REQUEST_PAIRING:
            if (!data || call->size < 2 || data[0] > LAST_PAIRING_RADIO ||
                data[1] > LAST_PAIRING_STATE)
                return DIAGNOSTIC_INVALID;
            request_pairing(data[0], data[1]);
            return 0;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t set_dry_run_mode(const DiagnosticCall *call)
{
    if (!call->size)
        return DIAGNOSTIC_INVALID;
    set_dry_run(call->data[0]);
    if (call->capacity) {
        call->out[0] = dry_run();
        *call->written = 1;
    }
    return 0;
}

/* Hands a command to the radio chip: the command, a length and that many
 * bytes. The two that change its mode are taken only in a dry run. */
static uint8_t radio_command(const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    if (call->size < 2)
        return DIAGNOSTIC_INVALID;
    uint8_t length = data[1];
    if ((uint8_t)(call->size - 2) < length)
        return DIAGNOSTIC_INVALID;
    uint8_t cmd = data[0];
    if ((cmd == RADIO_CMD_MODE || cmd == RADIO_CMD_RESET) && !dry_run()) {
        trace_log("mbx L RxReject c%02X dry0", cmd);
        return DIAGNOSTIC_INVALID;
    }
    output_command(cmd, data + 2, length);
    return 0;
}

/* Operations 1 to 17 of the event group: a value and a detail byte, checked
 * against the range of each operation and then dropped. Kept from the factory
 * image, where they do no more than this; a host can reach them. */
static uint8_t check_event(uint8_t op, const DiagnosticCall *call)
{
    if (call->size < 2)
        return DIAGNOSTIC_INVALID;
    uint8_t value = call->data[0];
    uint8_t detail = call->data[1];
    switch (op) {
        case 1:
            if ((value != 1 && value != 2) || detail)
                return DIAGNOSTIC_INVALID;
            break;
        case 5:
        case 11:
        case 17:
            if (value || detail)
                return DIAGNOSTIC_INVALID;
            break;
        case 6:
        case 7:
        case 8:
        case 12:
        case 15:
        case 16:
            if (value > 1 || detail)
                return DIAGNOSTIC_INVALID;
            break;
        case 13:
            if (value > 5 || detail)
                return DIAGNOSTIC_INVALID;
            break;
        case 14:
            if (value > 4 || detail)
                return DIAGNOSTIC_INVALID;
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_event(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_DRY_RUN:
            return set_dry_run_mode(call);
        case OP_RADIO_COMMAND:
            return radio_command(call);
        default:
            return check_event(op, call);
    }
}

static uint8_t inject_pairing(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_SIGNAL_PAIRING:
            signal_pairing();
            break;
        case OP_SIGNAL_CONNECTED:
            signal_connected();
            break;
        case OP_SIGNAL_CHECKED: /* wants an argument and does nothing with it */
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_haptics(uint8_t op, const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    switch (op) {
        case OP_REFRESH_HAPTICS:
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            if ((data[0] < FIRST_HAPTIC_GROUP || data[0] > LAST_HAPTIC_GROUP) &&
                data[0] != ALL_HAPTIC_GROUPS)
                return DIAGNOSTIC_INVALID;
            refresh_haptics(data[0]);
            return 0;
        case OP_PLAY_PULSE:
            if (call->size < 8)
                return DIAGNOSTIC_INVALID;
            if (data[0] > PULSE_CANCEL)
                return DIAGNOSTIC_INVALID;
            play_pulse((Pulse){.type = data[0],
                               .left = data[1],
                               .right = data[2],
                               .on_ms = get_le16(data + 3),
                               .off_ms = get_le16(data + 5),
                               .repeat = data[7]});
            return 0;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

/* Queues the active mapping to be loaded again, and answers with its slot
 * and size. */
static uint8_t reload_mapping(const DiagnosticCall *call)
{
    if (!mapping_active()) {
        trace_log("mbx Mp RldFail noRAM");
        return DIAGNOSTIC_NOT_READY;
    }
    uint8_t slot = mapping_slot();
    uint16_t length = mapping_size();
    mapping_enqueue(slot, mapping_data(), length);
    trace_log("mbx Mp RldPost sl%u n%u", slot, length);
    if (call->capacity >= 3) {
        call->out[0] = slot;
        put_le16(call->out + 1, length);
        *call->written = 3;
    }
    return 0;
}

/* Answers with the two version bytes and as much of the build string as
 * fits, without its terminator. */
static uint8_t mapping_version(const DiagnosticCall *call)
{
    MappingInfo info;
    mapping_info(&info);
    if (call->capacity >= 2) {
        call->out[0] = info.major;
        call->out[1] = info.minor;
        uint8_t n = 2;
        while (n < call->capacity && info.build[n - 2]) {
            call->out[n] = info.build[n - 2];
            ++n;
        }
        *call->written = n;
    }
    trace_log("mbx Mp LibVer %u.%u", info.major, info.minor);
    return 0;
}

/* Replaces the keyboard and mouse state of one report. The wheel is a
 * twelfth byte that an older host leaves out. */
static uint8_t inject_keyboard_state(const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    if (!data || call->size < 11)
        return DIAGNOSTIC_INVALID;
    KeyboardMouse state;
    memset(&state, 0, sizeof state);
    state.flags = data[0] & GROUP_DESKTOP;
    state.modifiers = data[1];
    state.keys[0] = data[2];
    state.keys[1] = data[3];
    state.keys[2] = data[4];
    state.mouse_buttons = data[5];
    state.dx = (int16_t)(int8_t)data[6];
    state.dy = (int16_t)(int8_t)data[7];
    if (call->size >= 12)
        state.wheel = (int8_t)data[11];
    state.consumer_keys = data[8];
    state.system_bytes[0] = data[9];
    state.system_bytes[1] = data[10];
    inject_keyboard(&state);
    if (call->capacity) {
        call->out[0] = state.flags;
        *call->written = 1;
    }
    trace_log("mbx Mp ExtInj flags=%02X", state.flags);
    return 0;
}

static uint8_t inject_mapping(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_RELOAD_MAPPING:
            return reload_mapping(call);
        case OP_MAPPING_VERSION:
            return mapping_version(call);
        case OP_INJECT_KEYBOARD:
            return inject_keyboard_state(call);
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t inject_calibration(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_START_CALIBRATION:
            request_calibration();
            break;
        case OP_END_CALIBRATION:
            request_calibration_end();
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_stick(uint8_t op, const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    switch (op) {
        case OP_OVERRIDE_BATTERY:
            if (call->size < 3)
                return DIAGNOSTIC_INVALID;
            override_battery(get_le16(data), data[2]);
            break;
        case OP_OVERRIDE_CONTROLS:
            if (!data || !call->size)
                return DIAGNOSTIC_INVALID;
            override_controls(data[0], data + 1, call->size - 1);
            break;
        case OP_CLEAR_OVERRIDES:
            clear_overrides();
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

/* A local edit: the operation, a source and, for all but the grip, a target.
 * Five bytes are asked for and three are read. */
static uint8_t local_edit(const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    if (call->size < 5 || data[0] < LOCAL_EDIT_BUTTON || data[0] > LOCAL_EDIT_STICK ||
        settings()->slot >= SLOT_COUNT)
        return DIAGNOSTIC_INVALID;
    LocalEdit edit = {.operation = data[0], .slot = settings()->slot, .source = data[1]};
    if (edit.operation != LOCAL_EDIT_GRIP) {
        edit.target = data[2];
        uint8_t last_target =
            edit.operation == LOCAL_EDIT_STICK ? LAST_STICK_TARGET : LAST_BUTTON_TARGET;
        if (edit.source > LAST_EDIT_SOURCE || edit.target > last_target)
            return DIAGNOSTIC_INVALID;
    }
    request_edit(&edit);
    return 0;
}

static uint8_t inject_patch(uint8_t op, const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    switch (op) {
        case OP_REQUEST_SLOT:
            if (call->size < 2)
                return DIAGNOSTIC_INVALID;
            request_slot(data[0], data[1]);
            return 0;
        case OP_REQUEST_RESET:
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            request_reset(data[0]);
            return 0;
        case OP_SAVE_CALIBRATION:
            save_stick_calibration();
            return 0;
        case OP_REQUEST_MODE:
            if (!call->size || data[0] < CONNECTION_DONGLE || data[0] > CONNECTION_LAST)
                return DIAGNOSTIC_INVALID;
            request_mode(data[0]);
            return 0;
        case OP_LOCAL_EDIT:
            return local_edit(call);
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t inject_power(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_REBOOT:
            trace_log("PWR reset inject");
            request_reboot();
            return 0;
        case OP_SET_PERCENT:
            if (!call->data || !call->size)
                return DIAGNOSTIC_INVALID;
            status_percent(call->data[0] > LAST_BATTERY_LEVEL ? LAST_BATTERY_LEVEL : call->data[0]);
            return 0;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t inject_status(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_INDICATE_SCAN:
            status_extra(EXTRA_SCAN);
            indicate_scan();
            break;
        case OP_INDICATE_PAIRING:
            status_extra(EXTRA_PAIRING);
            indicate_pairing();
            break;
        case OP_INDICATE_DISCONNECTED:
            status_extra(EXTRA_DISCONNECTED);
            indicate_disconnected();
            break;
        case OP_INDICATE_CONNECTED:
            status_extra(EXTRA_CONNECTED);
            indicate_connected();
            break;
        case OP_POST_LINK_READY:
            post_link_ready();
            break;
        case OP_INDICATE_LINK:
            status_extra(EXTRA_CONNECTED);
            indicate_link();
            break;
        case OP_REFRESH_INDICATION:
            status_extra(EXTRA_PAIRING);
            refresh_indication();
            break;
        case OP_CLEAR_INDICATION:
            clear_indication();
            break;
        case OP_SHOW_OFF:
            override_indication(DISPLAY_OFF);
            break;
        case OP_SHOW_TRANSITION:
            override_indication(DISPLAY_TRANSITION);
            break;
        case OP_SHOW_PROFILE:
            override_indication(DISPLAY_PROFILE);
            break;
        case OP_SHOW_DOCK:
            override_indication(DISPLAY_DOCK);
            break;
        case OP_SHOW_CALIBRATION:
            override_indication(DISPLAY_CALIBRATION);
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static const InjectionGroup injections[] = {
    {INJECT_PATCH, inject_patch},
    {INJECT_STICK, inject_stick},
    {INJECT_CALIBRATION, inject_calibration},
    {INJECT_MAPPING, inject_mapping},
    {INJECT_HAPTICS, inject_haptics},
    {INJECT_POWER, inject_power},
    {INJECT_PAIRING, inject_pairing},
    {INJECT_EVENT, inject_event},
    {INJECT_STATUS, inject_status},
    {INJECT_MODE, inject_mode},
};

static Injection *find_injection(uint8_t group)
{
    for (unsigned i = 0; i < ARRAY_SIZE(injections); ++i)
        if (injections[i].id == group)
            return injections[i].run;
    return NULL;
}

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
               uint8_t capacity, uint8_t *written)
{
    if (!written)
        return DIAGNOSTIC_INVALID;
    *written = 0;
    Injection *run = find_injection(group);
    if (!run)
        return DIAGNOSTIC_UNKNOWN;
    DiagnosticCall call = {
        .data = data, .size = size, .out = out, .capacity = capacity, .written = written};
    return run(op, &call);
}
