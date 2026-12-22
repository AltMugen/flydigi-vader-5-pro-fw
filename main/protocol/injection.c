#include "protocol/injection.h"
#include "base/trace.h"
#include "base/util.h"
#include "display/board_pairing.h"
#include "display/display.h"
#include "display/indication.h"
#include "haptics/notify.h"
#include "input/calibration.h"
#include "input/calibration_session.h"
#include "input/overrides.h"
#include "input/process.h"
#include "mapping/mapping.h"
#include "profile/cache.h"
#include "protocol/command.h"
#include "protocol/keyboard.h"
#include "protocol/radio_commands.h"
#include "protocol/signals.h"
#include "system/change_queue.h"
#include "system/local_edit.h"
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <stddef.h>
#include <string.h>

/* One call of an injection: the arguments that follow the operation, and
 * the room for an answer. */
typedef struct {
    const uint8_t *data; /* points into the request even when size is zero */
    uint8_t size;
    uint8_t *out;
    uint8_t capacity;
    uint8_t *written; /* how much of out was filled; zero until a handler says otherwise */
} DiagnosticCall;

typedef DiagnosticStatus Injection(uint8_t op, const DiagnosticCall *call);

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

/* INJECT_EVENT. Operations 1 to 17 are in check_event(). */
enum { OP_DRY_RUN = 0x80, OP_RADIO_COMMAND = 0x81 };

/* INJECT_PAIRING */
enum { OP_SIGNAL_PAIRING = 1, OP_SIGNAL_CONNECTED = 2, OP_SIGNAL_CHECKED = 3 };

/* INJECT_HAPTICS */
enum { OP_REFRESH_HAPTICS = 1, OP_PLAY_PULSE = 2 };

/* OP_REFRESH_HAPTICS takes a HapticReload. It also takes 3, which the factory
 * image accepts and which reloads nothing. */
enum { EMPTY_HAPTIC_GROUP = 3 };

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

typedef struct __attribute__((packed)) {
    uint8_t transport; /* Transport */
    uint8_t link;      /* LinkStatus */
} PairingArgs;

_Static_assert(sizeof(PairingArgs) == 2, "pairing injection");

static DiagnosticStatus inject_mode(uint8_t op, const DiagnosticCall *call)
{
    const PairingArgs *args = (const PairingArgs *)call->data;
    switch (op) {
        case OP_SHOW_PAIRING:
            request_pairing_display();
            return DIAGNOSTIC_OK;
        case OP_REQUEST_PAIRING:
            if (call->size < sizeof *args || args->transport > TRANSPORT_INJECTED ||
                args->link > LINK_LAST)
                return DIAGNOSTIC_INVALID;
            request_pairing(args->transport, args->link);
            return DIAGNOSTIC_OK;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static DiagnosticStatus set_dry_run_mode(const DiagnosticCall *call)
{
    if (!call->size)
        return DIAGNOSTIC_INVALID;
    set_dry_run(call->data[0] != 0);
    if (call->capacity) {
        call->out[0] = dry_run();
        *call->written = 1;
    }
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint8_t command; /* RadioCommand */
    uint8_t length;
    uint8_t payload[];
} RadioCommandArgs;

_Static_assert(sizeof(RadioCommandArgs) == 2, "radio command injection");

/* Carries out a command of the radio chip as if the chip had sent it.
 * RADIO_CMD_MODE and RADIO_CMD_RESET are refused unless a dry run is on,
 * which then only traces them. The others pass in either case; what a dry
 * run holds back of them is listed at RadioCommands.dry. */
static DiagnosticStatus radio_command(const DiagnosticCall *call)
{
    const RadioCommandArgs *args = (const RadioCommandArgs *)call->data;
    if (call->size < sizeof *args || call->size - sizeof *args < args->length)
        return DIAGNOSTIC_INVALID;
    uint8_t cmd = args->command;
    if ((cmd == RADIO_CMD_MODE || cmd == RADIO_CMD_RESET) && !dry_run()) {
        trace_log("mbx L RxReject c%02X dry0", cmd);
        return DIAGNOSTIC_INVALID;
    }
    output_command(cmd, args->payload, args->length);
    return DIAGNOSTIC_OK;
}

/* Operations 1 to 17 of the event group: a value and a detail byte, checked
 * against the range of each operation and then dropped. Kept from the factory
 * image, where they do no more than this; a host can reach them. */
typedef struct __attribute__((packed)) {
    uint8_t value;
    uint8_t detail; /* always zero */
} EventArgs;

_Static_assert(sizeof(EventArgs) == 2, "event injection");

/* The values each operation takes. An operation that is not here is unknown. */
static const struct {
    uint8_t op, first, last;
} event_ranges[] = {
    {1, 1, 2},  {5, 0, 0},  {6, 0, 1},  {7, 0, 1},  {8, 0, 1},  {11, 0, 0},
    {12, 0, 1}, {13, 0, 5}, {14, 0, 4}, {15, 0, 1}, {16, 0, 1}, {17, 0, 0},
};

static DiagnosticStatus check_event(uint8_t op, const DiagnosticCall *call)
{
    const EventArgs *args = (const EventArgs *)call->data;
    if (call->size < sizeof *args)
        return DIAGNOSTIC_INVALID;
    for (unsigned i = 0; i < ARRAY_SIZE(event_ranges); ++i) {
        if (event_ranges[i].op != op)
            continue;
        if (args->value < event_ranges[i].first || args->value > event_ranges[i].last ||
            args->detail)
            return DIAGNOSTIC_INVALID;
        return DIAGNOSTIC_OK;
    }
    return DIAGNOSTIC_UNKNOWN;
}

static DiagnosticStatus inject_event(uint8_t op, const DiagnosticCall *call)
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

static DiagnosticStatus inject_pairing(uint8_t op, const DiagnosticCall *call)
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
    return DIAGNOSTIC_OK;
}

static DiagnosticStatus refresh_haptics(const DiagnosticCall *call)
{
    if (!call->size)
        return DIAGNOSTIC_INVALID;
    uint8_t group = call->data[0];
    if (group != RELOAD_TRIGGERS && group != RELOAD_GRIPS && group != EMPTY_HAPTIC_GROUP &&
        group != RELOAD_ALL)
        return DIAGNOSTIC_INVALID;
    request_haptics_reload(group);
    return DIAGNOSTIC_OK;
}

/* The fields of Pulse. */
typedef struct __attribute__((packed)) {
    uint8_t type; /* PULSE_CUSTOM or PULSE_CANCEL */
    uint8_t left, right;
    uint16_t on_ms, off_ms;
    uint8_t repeat;
} PulseArgs;

_Static_assert(sizeof(PulseArgs) == 8, "pulse injection");

static DiagnosticStatus play_pulse(const DiagnosticCall *call)
{
    const PulseArgs *args = (const PulseArgs *)call->data;
    if (call->size < sizeof *args || args->type > PULSE_CANCEL)
        return DIAGNOSTIC_INVALID;
    request_pulse((Pulse){.type = args->type,
                          .left = args->left,
                          .right = args->right,
                          .on_ms = args->on_ms,
                          .off_ms = args->off_ms,
                          .repeat = args->repeat});
    return DIAGNOSTIC_OK;
}

static DiagnosticStatus inject_haptics(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_REFRESH_HAPTICS:
            return refresh_haptics(call);
        case OP_PLAY_PULSE:
            return play_pulse(call);
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

typedef struct __attribute__((packed)) {
    uint8_t slot;
    uint16_t size;
} ReloadReply;

_Static_assert(sizeof(ReloadReply) == 3, "mapping reload reply");

/* Queues the active mapping to be loaded again, and answers with its slot
 * and size. */
static DiagnosticStatus reload_mapping(const DiagnosticCall *call)
{
    if (!cache_active()) {
        trace_log("mbx Mp RldFail noRAM");
        return DIAGNOSTIC_NOT_READY;
    }
    uint8_t slot = cache_slot();
    uint16_t length = cache_size();
    mapping_enqueue(slot, cache_data(), length);
    trace_log("mbx Mp RldPost sl%u n%u", slot, length);
    if (call->capacity >= sizeof(ReloadReply)) {
        *(ReloadReply *)call->out = (ReloadReply){.slot = slot, .size = length};
        *call->written = sizeof(ReloadReply);
    }
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint8_t major, minor;
    char build[]; /* as much of the string as fits, without its terminator */
} VersionReply;

_Static_assert(sizeof(VersionReply) == 2, "mapping version reply");

static DiagnosticStatus mapping_version(const DiagnosticCall *call)
{
    MappingInfo info;
    mapping_info(&info);
    if (call->capacity >= sizeof(VersionReply)) {
        VersionReply *reply = (VersionReply *)call->out;
        reply->major = info.major;
        reply->minor = info.minor;
        uint8_t room = call->capacity - sizeof *reply;
        uint8_t n = 0;
        while (n < room && info.build[n]) {
            reply->build[n] = info.build[n];
            ++n;
        }
        *call->written = sizeof *reply + n;
    }
    trace_log("mbx Mp LibVer %u.%u", info.major, info.minor);
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint8_t groups; /* MOUSE to SYSTEM_CONTROL, see base/frame.h */
    uint8_t modifiers, keys[3], mouse_buttons;
    int8_t dx, dy;
    uint8_t consumer_keys, system_keys[2];
    int8_t wheel; /* an older host leaves this byte out */
} KeyboardArgs;

_Static_assert(sizeof(KeyboardArgs) == 12 && offsetof(KeyboardArgs, wheel) == 11,
               "keyboard injection");

/* Replaces the keyboard and mouse state of one report. */
static DiagnosticStatus inject_keyboard_state(const DiagnosticCall *call)
{
    const KeyboardArgs *args = (const KeyboardArgs *)call->data;
    if (call->size < offsetof(KeyboardArgs, wheel))
        return DIAGNOSTIC_INVALID;
    KeyboardMouse state;
    memset(&state, 0, sizeof state);
    state.flags = args->groups & GROUP_DESKTOP;
    state.modifiers = args->modifiers;
    memcpy(state.keys, args->keys, sizeof state.keys);
    state.mouse_buttons = args->mouse_buttons;
    state.dx = (int16_t)args->dx;
    state.dy = (int16_t)args->dy;
    if (call->size >= sizeof *args)
        state.wheel = args->wheel;
    state.consumer_keys = args->consumer_keys;
    memcpy(state.system_bytes, args->system_keys, sizeof state.system_bytes);
    inject_keyboard(&state);
    if (call->capacity) {
        call->out[0] = state.flags;
        *call->written = 1;
    }
    trace_log("mbx Mp ExtInj flags=%02X", state.flags);
    return DIAGNOSTIC_OK;
}

static DiagnosticStatus inject_mapping(uint8_t op, const DiagnosticCall *call)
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

static DiagnosticStatus inject_calibration(uint8_t op, const DiagnosticCall *call)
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
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint16_t mv;
    uint8_t enabled;
} BatteryArgs;

_Static_assert(sizeof(BatteryArgs) == 3, "battery injection");

typedef struct __attribute__((packed)) {
    uint8_t flags;    /* which controls follow, see override_controls() */
    uint8_t values[]; /* laid out as input/overrides.c reads them */
} ControlsArgs;

_Static_assert(sizeof(ControlsArgs) == 1, "controls injection");

static DiagnosticStatus inject_stick(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_OVERRIDE_BATTERY: {
            const BatteryArgs *args = (const BatteryArgs *)call->data;
            if (call->size < sizeof *args)
                return DIAGNOSTIC_INVALID;
            override_battery(args->mv, args->enabled != 0);
            break;
        }
        case OP_OVERRIDE_CONTROLS: {
            const ControlsArgs *args = (const ControlsArgs *)call->data;
            if (call->size < sizeof *args)
                return DIAGNOSTIC_INVALID;
            override_controls(args->flags, args->values, call->size - sizeof *args);
            break;
        }
        case OP_CLEAR_OVERRIDES:
            clear_overrides();
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint8_t operation; /* LocalEditOp */
    uint8_t source;    /* the grip level for LOCAL_EDIT_GRIP */
    uint8_t target;    /* for all but the grip */
    uint8_t unused[2]; /* asked for and not read */
} EditArgs;

_Static_assert(sizeof(EditArgs) == 5, "local edit injection");

static DiagnosticStatus local_edit(const DiagnosticCall *call)
{
    const EditArgs *args = (const EditArgs *)call->data;
    if (call->size < sizeof *args || args->operation < LOCAL_EDIT_BUTTON ||
        args->operation > LOCAL_EDIT_STICK || settings()->slot >= SLOT_COUNT)
        return DIAGNOSTIC_INVALID;
    LocalEdit edit = {
        .operation = args->operation, .slot = settings()->slot, .source = args->source};
    if (edit.operation != LOCAL_EDIT_GRIP) {
        edit.target = args->target;
        uint8_t last_target =
            edit.operation == LOCAL_EDIT_STICK ? LAST_STICK_TARGET : LAST_BUTTON_TARGET;
        if (edit.source > LAST_EDIT_SOURCE || edit.target > last_target)
            return DIAGNOSTIC_INVALID;
    }
    request_edit(&edit);
    return DIAGNOSTIC_OK;
}

typedef struct __attribute__((packed)) {
    uint8_t source; /* who asks, see request_slot() */
    uint8_t slot;
} SlotArgs;

_Static_assert(sizeof(SlotArgs) == 2, "slot injection");

static DiagnosticStatus inject_patch(uint8_t op, const DiagnosticCall *call)
{
    const uint8_t *data = call->data;
    switch (op) {
        case OP_REQUEST_SLOT: {
            const SlotArgs *args = (const SlotArgs *)data;
            if (call->size < sizeof *args)
                return DIAGNOSTIC_INVALID;
            request_slot(args->source, args->slot);
            return DIAGNOSTIC_OK;
        }
        case OP_REQUEST_RESET:
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            request_reset(data[0]);
            return DIAGNOSTIC_OK;
        case OP_SAVE_CALIBRATION:
            save_stick_calibration();
            return DIAGNOSTIC_OK;
        case OP_REQUEST_MODE: {
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            uint8_t mode = data[0];
            if (mode < CONNECTION_DONGLE || mode > CONNECTION_LAST)
                return DIAGNOSTIC_INVALID;
            request_mode(mode);
            return DIAGNOSTIC_OK;
        }
        case OP_LOCAL_EDIT:
            return local_edit(call);
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static DiagnosticStatus inject_power(uint8_t op, const DiagnosticCall *call)
{
    switch (op) {
        case OP_REBOOT:
            trace_log("PWR reset inject");
            request_reboot();
            return DIAGNOSTIC_OK;
        case OP_SET_PERCENT: {
            if (!call->size)
                return DIAGNOSTIC_INVALID;
            uint8_t level = call->data[0];
            status_percent(level > LAST_BATTERY_LEVEL ? LAST_BATTERY_LEVEL : level);
            return DIAGNOSTIC_OK;
        }
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

/* The operations of INJECT_STATUS up to OP_CLEAR_INDICATION: each records
 * an IndicationMode, if it has one, and then does its work. Four of them only
 * record it: the factory image also told a peripheral that it does not drive. */
static const struct {
    uint8_t op;
    IndicationMode extra;   /* IND_UNSET when nothing is recorded */
    void (*indicate)(void); /* NULL when there is nothing to do */
} indications[] = {
    {OP_INDICATE_SCAN, IND_CHARGING, NULL},
    {OP_INDICATE_PAIRING, IND_DOCK_CHARGING, refresh_indication},
    {OP_INDICATE_DISCONNECTED, IND_IDLE, NULL},
    {OP_INDICATE_CONNECTED, IND_DOCK_CONNECTED, NULL},
    {OP_POST_LINK_READY, IND_UNSET, post_link_ready},
    {OP_INDICATE_LINK, IND_DOCK_CONNECTED, NULL},
    {OP_REFRESH_INDICATION, IND_DOCK_CHARGING, refresh_indication},
    {OP_CLEAR_INDICATION, IND_UNSET, clear_indication},
};

/* The operations of INJECT_STATUS that show one mode in place of the
 * indication. */
static const struct {
    uint8_t op;
    DisplayMode mode;
} display_overrides[] = {
    {OP_SHOW_OFF, DISPLAY_OFF},
    {OP_SHOW_TRANSITION, DISPLAY_TRANSITION},
    {OP_SHOW_PROFILE, DISPLAY_PROFILE},
    {OP_SHOW_DOCK, DISPLAY_DOCK},
    {OP_SHOW_CALIBRATION, DISPLAY_CALIBRATION},
};

static DiagnosticStatus inject_status(uint8_t op, const DiagnosticCall *call)
{
    for (unsigned i = 0; i < ARRAY_SIZE(indications); ++i) {
        if (indications[i].op == op) {
            if (indications[i].extra != IND_UNSET)
                status_extra(indications[i].extra);
            if (indications[i].indicate)
                indications[i].indicate();
            return DIAGNOSTIC_OK;
        }
    }
    for (unsigned i = 0; i < ARRAY_SIZE(display_overrides); ++i) {
        if (display_overrides[i].op == op) {
            override_indication(display_overrides[i].mode);
            return DIAGNOSTIC_OK;
        }
    }
    return DIAGNOSTIC_UNKNOWN;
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

DiagnosticStatus inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                        uint8_t capacity, uint8_t *written)
{
    *written = 0;
    Injection *run = find_injection(group);
    if (!run)
        return DIAGNOSTIC_UNKNOWN;
    DiagnosticCall call = {
        .data = data, .size = size, .out = out, .capacity = capacity, .written = written};
    return run(op, &call);
}
