#include "lighting/display.h"
#include "lighting/indication.h"
#include "diagnostics.h"
#include "log.h"
#include "modes.h"
#include "signals.h"
#include "haptics/profile.h"
#include "haptics/pulse.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "system/events.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stddef.h>

extern const char trace_power_inject[], trace_dry_reject[];

typedef struct {
    uint8_t id;
    Injection *run;
} InjectionGroup;

enum { INVALID = 0xfd, UNKNOWN = 0xfe };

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
            return INVALID;
        request_pairing(data[0], data[1]);
        return 0;
    default:
        return UNKNOWN;
    }
}

static uint8_t inject_event(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    if (op == 0x80) {
        if (!size)
            return INVALID;
        set_test_mode(data[0]);
        if (capacity) {
            out[0] = test_mode();
            *written = 1;
        }
        return 0;
    }
    if (op == 0x81) {
        if (size < 2)
            return INVALID;
        uint8_t length = data[1];
        if ((uint8_t)(size - 2) < length)
            return INVALID;
        uint8_t cmd = data[0];
        if ((cmd == 0x31 || cmd == 0x3f) && !test_mode()) {
            trace_log(trace_dry_reject, cmd);
            return INVALID;
        }
        return test_command(cmd, data + 2, length);
    }
    if (size < 2)
        return INVALID;
    uint8_t value = data[0];
    uint8_t detail = data[1];
    switch (op) {
    case 1:
        if ((value != 1 && value != 2) || detail)
            return INVALID;
        break;
    case 5: case 11: case 17:
        if (value || detail)
            return INVALID;
        break;
    case 6: case 7: case 8: case 12: case 15: case 16:
        if (value > 1 || detail)
            return INVALID;
        break;
    case 13:
        if (value > 5 || detail)
            return INVALID;
        break;
    case 14:
        if (value > 4 || detail)
            return INVALID;
        break;
    default:
        return UNKNOWN;
    }
    record_event(op, value, detail);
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
            return INVALID;
        signal_reset(data[0]);
        break;
    default:
        return UNKNOWN;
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
            return INVALID;
        if ((data[0] < 1 || data[0] > 3) && data[0] != 0xff)
            return INVALID;
        refresh_haptics(data[0]);
        return 0;
    case 2:
        if (size < 8)
            return INVALID;
        if (data[0] > 1)
            return INVALID;
        play_pulse((Pulse){
            .type = data[0], .left = data[1], .right = data[2],
            .on_ms = data[3] | data[4] << 8, .off_ms = data[5] | data[6] << 8,
            .repeat = data[7]
        });
        return 0;
    default:
        return UNKNOWN;
    }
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
        return UNKNOWN;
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
            return INVALID;
        override_battery(data[0] | data[1] << 8, data[2]);
        break;
    case 2:
        if (!data || !size)
            return INVALID;
        override_controls(data[0], data + 1, size - 1);
        break;
    case 3:
        clear_overrides();
        break;
    default:
        return UNKNOWN;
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
            return INVALID;
        request_slot(data[0], data[1]);
        break;
    case 2:
        if (!size)
            return INVALID;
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
        return INVALID;
    case 5: {
        if (size < 5 || data[0] < 1 || data[0] > 4 || settings()->slot >= 4)
            return INVALID;
        LocalEdit edit;
        edit.operation = data[0];
        edit.slot = settings()->slot;
        if (edit.operation == 3) {
            edit.source = data[1];
        } else {
            edit.source = data[1];
            edit.target = data[2];
            if (edit.operation == 4) {
                if (edit.source > 21 || edit.target > 7)
                    return INVALID;
            } else if (edit.source > 21 || edit.target > 13) {
                return INVALID;
            }
        }
        request_edit(&edit);
        break;
    }
    default:
        return UNKNOWN;
    }
    return 0;
}

static uint8_t inject_power(uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
                            uint8_t capacity, uint8_t *written)
{
    *written = 0;
    switch (op) {
    case 1:
        trace_log(trace_power_inject);
        request_reboot();
        return 0;
    case 2: {
        if (!data || !size)
            return INVALID;
        uint8_t percent = data[0] > 10 ? 10 : data[0];
        LinkState state = *link_state();
        state.percent = percent;
        update_record(UPDATE_LINK, &state, sizeof(state), 0);
        return 0;
    }
    default:
        return UNKNOWN;
    }
}

static inline void indicate_status(uint8_t value)
{
    LinkState status = *link_state();
    status.extra = value;
    update_record(UPDATE_LINK, &status, sizeof(status), 0);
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
        return UNKNOWN;
    }
    return 0;
}

Injection inject_mapping;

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

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size,
               uint8_t *out, uint8_t capacity, uint8_t *written)
{
    if (!written)
        return 0xfd;
    *written = 0;
    for (unsigned i = 0; injections[i].run; i++) {
        if (injections[i].id == group)
            return injections[i].run(op, data, size, out, capacity, written);
    }
    return 0xfe;
}
