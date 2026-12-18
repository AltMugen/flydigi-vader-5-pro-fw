#include "display.h"
#include "driver/delay.h"
#include "driver/monitor.h"
#include "driver/pins.h"
#include "protocol/board.h"
#include "protocol/companion.h"
#include "system/device.h"
#include "system/pairing.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

extern const uint8_t strip_leds[6], button_leds[4];

typedef struct {
    uint8_t status, charging, power, link, buttons[4];
} WakeReport;

typedef struct {
    uint8_t type, data[4], length;
} DisplayEvent;

static uint8_t display_mode = DISPLAY_PROFILE;
static uint8_t display_set, forced;
static uint32_t sequence;
static BoardDisplay previous;
uint8_t display_valid;
uint8_t allow_pairing, pairing_seen, last_pairing, changes, repeats;
uint8_t output_mode;
static DisplayEvent events[4];
static uint8_t head;
uint8_t tail;
static uint8_t count;
uint8_t pairing_wait, pairing_requested;
uint32_t pairing_start_ms, last_probe;
uint8_t shutdown_stage;
uint32_t shutdown_start, last_off, last_version;
uint8_t shutdown_retries;
uint8_t animation_pending;
uint16_t animation_size;
uint8_t animation_data[500];
uint8_t colors_pending;
uint16_t colors_size;
uint8_t colors[100];

void handle_pairing_code(uint8_t code)
{
    uint8_t kind = code >> 4, state = code & 15;
    if (state > 3 || (kind != 1 && kind != 3))
        return;
    if (pairing_seen && last_pairing == code) {
        if (repeats < 255)
            ++repeats;
        return;
    }
    pairing_seen = 1;
    last_pairing = code;
    if (changes < 255)
        ++changes;
    if (!allow_pairing)
        return;
    if (state == 2)
        reset_current_pairing();
    else if (state == 1 && kind != 1)
        mark_paired();
    request_pairing(kind == 1 ? 0 : 1, state);
}

void save_board_version(const uint8_t version[2])
{
    DeviceInfo info = *device_info();
    if (info.versions[0][0] != version[0] || info.versions[0][1] != version[1]) {
        info.versions[0][0] = version[0];
        info.versions[0][1] = version[1];
        update_record(UPDATE_DEVICE, &info, sizeof info, 0);
    }
}

static bool direct_mode(const LinkState *s)
{
    return s->mode == 1 || s->mode == 3;
}

static uint8_t display_transport(const LinkState *s)
{
    if (direct_mode(s) && (!s->transport || companion_mode() == 2))
        return 0;
    return s->transport;
}

static uint8_t transport_icon(void)
{
    const LinkState *s = link_state();
    uint8_t transport = display_transport(s);
    uint8_t group = 0x10;
    if (transport)
        group = direct_mode(s) ? 0x20 : 0x30;
    uint8_t index = s->mode - 3;
    return group | (index < 4 ? button_leds[index] : 1);
}

static uint8_t link_icon(const LinkState *s)
{
    uint8_t transport = display_transport(s);
    if (!transport && (s->mode == 1 || s->mode == 3))
        return 1;
    return s->link;
}

static uint8_t board_indicator(void)
{
    const LinkState *s = link_state();
    if (power_interlock() || s->startup == 1)
        return 0;
    if (!s->charging && (s->battery_low || s->cable))
        return 0;
    if (display_set && forced && display_mode == DISPLAY_TRANSITION)
        return 1;
    if (link_icon(s) == 1 || (direct_mode(s) && companion_mode() == 2))
        return 1;
    if (!s->transport)
        return 1;
    /* The remote path samples the power flags again after querying the board. */
    if (!s->charging && (s->battery_low || s->cable))
        return 0;
    return 1;
}

static uint8_t battery_icon(void)
{
    const LinkState *s = link_state();
    uint8_t power = s->battery_low;
    uint8_t remote = companion_power();
    uint8_t level = s->percent & 15;
    if (!power_interlock() && s->startup != 1 && s->charging && s->transport != 2)
        power = 0;
    else if (remote == 1 || remote == 2)
        power = remote;
    power &= 15;
    if (!device_status()->battery_level && power == 0)
        level = 2;
    return power << 4 | level;
}

void update_display(uint8_t force)
{
    BoardDisplay state;
    state.transport = transport_icon();
    state.link = link_icon(link_state());
    state.enabled = board_indicator();
    state.battery = battery_icon();
    state.mode = display_set ? display_mode : DISPLAY_PROFILE;
    if (!force && display_valid && memcmp(&state, &previous, sizeof state) == 0)
        return;
    if (board_display(&state)) {
        previous = state;
        display_valid = 1;
        ++sequence;
    }
}

static uint8_t slow_receive(void)
{
    const LinkState *s = link_state();
    if (s->mode == 1 || s->mode == 2) {
        uint8_t transport = display_transport(s);
        if (!transport)
            return 0;
    }
    return 1;
}

uint8_t poll_board(WakeReport *wake)
{
    BoardReport report;
    monitor_sent(0);
    uint8_t ok = board_exchange(NULL, &report, slow_receive());
    if (!ok) {
        monitor_error(0, 2);
        display_valid = 0;
        return 0;
    }
    monitor_received(0);
    handle_pairing_code(report.pairing);
    wake->status = report.status;
    wake->charging = board_indicator();
    wake->power = report.power;
    wake->link = report.link;
    for (unsigned i = 0; i < 4; ++i)
        wake->buttons[i] = report.buttons[i];
    return ok;
}

int display_event_pending(void)
{
    return count != 0;
}

int take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!count)
        return 0;
    const DisplayEvent *event = &events[head];
    *type = event->type;
    *length = event->length;
    if (data && capacity)
        memcpy(data, event->data, capacity < event->length ? capacity : event->length);
    head = (head + 1) % 4;
    --count;
    return 1;
}

uint8_t pairing_code(void)
{
    return last_pairing;
}

uint8_t pairing_enabled(void)
{
    return allow_pairing;
}

uint8_t pairing_changes(void)
{
    return changes;
}

uint8_t pairing_repeats(void)
{
    return repeats;
}

int check_wake_input(void)
{
    WakeReport wake;
    int ok;
    for (uint8_t i = 0; i < 10; ++i) {
        ok = poll_board(&wake);
        if (!ok)
            return 0;
        if (wake.power || wake.link) {
            companion_status(wake.charging, wake.power, wake.link);
            return 0;
        }
        delay_ms(20);
    }
    return ok;
}

void set_display(uint8_t mode)
{
    if (mode > DISPLAY_CALIBRATION)
        return;
    display_mode = mode;
    display_set = 1;
    forced = 0;
}

void force_display(uint8_t mode)
{
    if (mode > DISPLAY_CALIBRATION)
        return;
    display_mode = mode;
    display_set = 1;
    forced = 1;
}

uint32_t start_display(uint8_t mode)
{
    force_display(mode);
    display_valid = 0;
    return sequence;
}

int display_ready(uint8_t mode, uint32_t before)
{
    return mode <= DISPLAY_CALIBRATION && display_valid && previous.mode == mode
           && sequence != before;
}

static inline int probe(uint8_t *version)
{
    const DeviceInfo *info = device_info();
    return board_version(info->main_version, version, info->model);
}

int startup_indicator(void)
{
    {
        uint8_t version[2] = {1, 0};
        for (uint8_t i = 0; i < 30; ++i) {
            if (probe(version)) {
                save_board_version(version);
                break;
            }
            delay_ms(10);
        }
    }
    update_display(1);
    uint16_t last = 0xffff;
    uint8_t matches = 0;
    WakeReport wake;
    for (uint8_t i = 0; i < 30; ++i) {
        int ok = poll_board(&wake);
        if (!ok) {
            delay_ms(20);
            continue;
        }
        uint16_t key = wake.charging << 8 | (wake.power & 15) << 4 | (wake.link & 15);
        if (key == last) {
            if (++matches >= 5) {
                companion_status(wake.charging, wake.power, wake.link);
                return ok;
            }
        } else {
            matches = 0;
        }
        last = key;
        delay_ms(20);
    }
    return 0;
}

void request_pairing_display(void)
{
    if (!pairing_requested && !pairing_wait)
        pairing_requested = 1;
}

int send_animation(const void *data, uint16_t length)
{
    if (!data || !length || length > sizeof animation_data)
        return 0;
    memcpy(animation_data, data, length);
    animation_size = length;
    animation_pending = 1;
    return 1;
}

int send_colors(const void *data, uint16_t length)
{
    if (!data || !length || length > sizeof colors)
        return 0;
    memcpy(colors, data, length);
    colors_size = length;
    colors_pending = 1;
    return 1;
}
