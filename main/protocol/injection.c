#include "display/display.h"
#include "display/indication.h"
#include "command.h"
#include "diagnostics.h"
#include "keyboard.h"
#include "log.h"
#include "modes.h"
#include "signals.h"
#include "haptics/profile.h"
#include "haptics/pulse.h"
#include "input/calibration.h"
#include "mapping/mapping.h"
#include "profile/current.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <string.h>

typedef uint8_t Injection(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                          uint8_t capacity, uint8_t *written);

typedef struct {
    uint8_t id;
    Injection *run;
} InjectionGroup;

static uint8_t inject_mode(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                           uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            show_pairing();
            return 0;
        case 2:
            if (!data || size < 2 || data[0] > 2 || data[1] > 3)
                return DIAGNOSTIC_INVALID;
            request_pairing(data[0], data[1]);
            return 0;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t inject_event(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op == 0x80) {
        if (!size)
            return DIAGNOSTIC_INVALID;
        set_dry_run(data[0]);
        if (capacity) {
            out[0] = dry_run();
            *written = 1;
        }
        return 0;
    }
    if (op == 0x81) {
        if (size < 2)
            return DIAGNOSTIC_INVALID;
        uint8_t length = data[1];
        if ((uint8_t)(size - 2) < length)
            return DIAGNOSTIC_INVALID;
        uint8_t cmd = data[0];
        if ((cmd == 0x31 || cmd == 0x3f) && !dry_run()) {
            trace_log("mbx L RxReject c%02X dry0", cmd);
            return DIAGNOSTIC_INVALID;
        }
        output_command(cmd, data + 2, length);
        return 0;
    }
    if (size < 2)
        return DIAGNOSTIC_INVALID;
    uint8_t value = data[0];
    uint8_t detail = data[1];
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

static uint8_t inject_pairing(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                              uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            signal_pairing();
            break;
        case 2:
            signal_connected();
            break;
        case 3:
            if (!size)
                return DIAGNOSTIC_INVALID;
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_haptics(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                              uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            if (!size)
                return DIAGNOSTIC_INVALID;
            if ((data[0] < 1 || data[0] > 3) && data[0] != 0xff)
                return DIAGNOSTIC_INVALID;
            refresh_haptics(data[0]);
            return 0;
        case 2:
            if (size < 8)
                return DIAGNOSTIC_INVALID;
            if (data[0] > 1)
                return DIAGNOSTIC_INVALID;
            play_pulse((Pulse){.type = data[0],
                               .left = data[1],
                               .right = data[2],
                               .on_ms = data[3] | data[4] << 8,
                               .off_ms = data[5] | data[6] << 8,
                               .repeat = data[7]});
            return 0;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static uint8_t inject_mapping(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                              uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op == 3) {
        if (!data || size < 11)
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
        if (size >= 12)
            state.wheel = (int8_t)data[11];
        state.consumer_keys = data[8];
        state.system_bytes[0] = data[9];
        state.system_bytes[1] = data[10];
        inject_keyboard(&state);
        if (capacity) {
            out[0] = state.flags;
            *written = 1;
        }
        trace_log("mbx Mp ExtInj flags=%02X", state.flags);
        return 0;
    }
    if (op == 2) {
        MappingInfo info;
        mapping_info(&info);
        if (capacity >= 2) {
            out[0] = info.major;
            out[1] = info.minor;
            *written = 2;
            unsigned n = 2;
            while ((uint8_t)n < capacity && info.build[n - 2]) {
                out[n] = info.build[n - 2];
                n = (uint8_t)(n + 1);
            }
            *written = n;
        }
        trace_log("mbx Mp LibVer %u.%u", info.major, info.minor);
        return 0;
    }
    if (op != 1)
        return DIAGNOSTIC_UNKNOWN;
    if (!mapping_active()) {
        trace_log("mbx Mp RldFail noRAM");
        return DIAGNOSTIC_NOT_READY;
    }
    uint8_t slot = mapping_slot();
    uint16_t length = mapping_size();
    mapping_enqueue(slot, mapping_data(), length);
    trace_log("mbx Mp RldPost sl%u n%u", slot, length);
    if (capacity >= 3) {
        out[0] = slot;
        out[1] = length;
        out[2] = length >> 8;
        *written = 3;
    }
    return 0;
}

static uint8_t inject_calibration(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                                  uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            request_calibration();
            break;
        case 2:
            request_calibration_end();
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_stick(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            if (size < 3)
                return DIAGNOSTIC_INVALID;
            override_battery(data[0] | data[1] << 8, data[2]);
            break;
        case 2:
            if (!data || !size)
                return DIAGNOSTIC_INVALID;
            override_controls(data[0], data + 1, size - 1);
            break;
        case 3:
            clear_overrides();
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_patch(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            if (size < 2)
                return DIAGNOSTIC_INVALID;
            request_slot(data[0], data[1]);
            break;
        case 2:
            if (!size)
                return DIAGNOSTIC_INVALID;
            request_reset(data[0]);
            break;
        case 3:
            save_stick_calibration();
            return 0;
        case 4:
            if (size && data[0] >= 1 && data[0] <= 6) {
                request_mode(data[0]);
                return 0;
            }
            return DIAGNOSTIC_INVALID;
        case 5: {
            if (size < 5 || data[0] < 1 || data[0] > 4 || settings()->slot >= 4)
                return DIAGNOSTIC_INVALID;
            LocalEdit edit = {.operation = data[0], .slot = settings()->slot, .source = data[1]};
            if (edit.operation != LOCAL_EDIT_GRIP) {
                edit.target = data[2];
                if (edit.operation == LOCAL_EDIT_STICK) {
                    if (edit.source > 21 || edit.target > 7)
                        return DIAGNOSTIC_INVALID;
                } else if (edit.source > 21 || edit.target > 13) {
                    return DIAGNOSTIC_INVALID;
                }
            }
            request_edit(&edit);
            break;
        }
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static uint8_t inject_power(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            trace_log("PWR reset inject");
            request_reboot();
            return 0;
        case 2: {
            if (!data || !size)
                return DIAGNOSTIC_INVALID;
            uint8_t percent = data[0] > 10 ? 10 : data[0];
            status_percent(percent);
            return 0;
        }
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
}

static inline void indicate_status(uint8_t value)
{
    status_extra(value);
}

static uint8_t inject_status(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                             uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
        case 1:
            indicate_status(2);
            indicate_scan();
            break;
        case 2:
            indicate_status(4);
            indicate_pairing();
            break;
        case 3:
            indicate_status(0);
            indicate_disconnected();
            break;
        case 4:
            indicate_status(1);
            indicate_connected();
            break;
        case 5:
            post_link_ready();
            break;
        case 6:
            indicate_status(1);
            indicate_link();
            break;
        case 7:
            indicate_status(4);
            refresh_indication();
            break;
        case 8:
            clear_indication();
            break;
        case 9:
            override_indication(0);
            break;
        case 10:
            override_indication(1);
            break;
        case 11:
            override_indication(2);
            break;
        case 12:
            override_indication(4);
            break;
        case 13:
            override_indication(5);
            break;
        default:
            return DIAGNOSTIC_UNKNOWN;
    }
    return 0;
}

static const InjectionGroup injections[] = {
    {0x01, inject_patch},
    {0x02, inject_stick},
    {0x03, inject_calibration},
    {0x04, inject_mapping},
    {0x07, inject_haptics},
    {0x0b, inject_power},
    {0x0e, inject_pairing},
    {0x08, inject_event},
    {0x09, inject_status},
    {0x10, inject_mode},
    {0, NULL},
};

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
               uint8_t capacity, uint8_t *written)
{
    if (!written)
        return DIAGNOSTIC_INVALID;
    *written = 0;
    for (unsigned i = 0; injections[i].run; i++) {
        if (injections[i].id == group)
            return injections[i].run(op, data, size, out, capacity, written);
    }
    return DIAGNOSTIC_UNKNOWN;
}
