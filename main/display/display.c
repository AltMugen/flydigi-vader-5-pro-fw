#include "display.h"
#include "lighting/animation.h"
#include "driver/board.h"
#include "driver/delay.h"
#include "driver/monitor.h"
#include "driver/pins.h"
#include "protocol/board.h"
#include "protocol/companion.h"
#include "protocol/output.h"
#include "system/device.h"
#include "system/pairing.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

typedef struct {
    uint8_t status, active, power, link, buttons[4];
} WakeReport;

typedef struct {
    uint8_t type, data[4], length;
} DisplayEvent;

enum { EVENT_CAPACITY = 4 };

/* The pairing byte of a board report: who reports in the high nibble, a
 * PairState in the low one. */
typedef enum {
    PAIR_KIND_CABLE = 1,   /* applied as TRANSPORT_CABLE */
    PAIR_KIND_WIRELESS = 3 /* applied as TRANSPORT_WIRELESS */
} PairKind;

/* request_pairing() takes the value as the new LinkStatus. What 3 means is
 * not known; it is accepted like the others. */
typedef enum {
    PAIR_STATE_SEARCHING,
    PAIR_STATE_LINKED,
    PAIR_STATE_RESET, /* the board dropped its peer, so the stored pairing goes too */
    PAIR_STATE_LAST = 3
} PairState;

/* The action byte of board_select() and board_pair(). */
typedef enum { BOARD_OFF, BOARD_CONNECT, BOARD_PAIR } BoardAction;

/* Switching the board off for OUTPUT_SHUTDOWN: wait, tell it to switch off
 * until it accepts or the retries run out, then wait for it to answer a
 * version request. */
typedef enum {
    SHUTDOWN_IDLE,
    SHUTDOWN_SETTLE,
    SHUTDOWN_SWITCH_OFF,
    SHUTDOWN_CONFIRM
} ShutdownStage;

enum {
    POLL_INTERVAL_MS = 20,  /* between two reads of the board's report */
    PROBE_INTERVAL_MS = 10, /* between two version requests */
    WAKE_POLLS = 10,
    STARTUP_PROBES = 30,
    STARTUP_POLLS = 30,
    STARTUP_MATCHES = 5, /* equal reports in a row before the state is taken */
    POWER_OFF_MS = 500,  /* the board stays off this long when the output changes */
    POWER_ON_MS = 300,   /* and gets this long before the first version request */
    OUTPUT_PROBES = 300,
    PAIRING_QUIET_MS = 900, /* no version request this soon after a pairing request */
    PAIRING_TIMEOUT_MS = 3000,
    SHUTDOWN_SETTLE_MS = 4000,
    SHUTDOWN_INTERVAL_MS = 100,
    SHUTDOWN_RETRIES = 50
};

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

/* Pairing. The board reports a pairing code; the last one and how often it
 * changed or repeated are kept for the host. allow_pairing says that codes
 * are acted on in this output mode. A pairing request waits in
 * pairing_requested for lights_update(), and pairing_wait is set while the
 * board is left alone after one. */
static uint8_t allow_pairing, pairing_seen, last_pairing, changes, repeats;
static uint8_t pairing_wait, pairing_requested;
static uint32_t pairing_start_ms, last_probe;

/* The OutputMode that select_output() set the board up for. */
static uint8_t output_mode;

/* Switching the board off, see ShutdownStage. The times are in ticks. */
static uint8_t shutdown_stage; /* ShutdownStage */
static uint32_t shutdown_start, last_off, last_version;
static uint8_t shutdown_retries;

/* What the board driver has to tell the app, oldest at head. Filled by
 * push_event(), emptied by take_display_event() and by OUTPUT_OFF. */
static struct {
    DisplayEvent queue[EVENT_CAPACITY];
    uint8_t head, tail, count;
} events;

/* One animation and one set of colours waiting for the board. send_*()
 * copies the data in, lights_update() sends one of them per pass. */
static struct {
    uint8_t animation_pending;
    uint16_t animation_size;
    uint8_t animation[500];
    uint8_t colors_pending;
    uint16_t colors_size;
    uint8_t colors[100];
} upload;

static void handle_pairing_code(uint8_t code)
{
    uint8_t kind = code >> 4, state = code & 15;
    if (state > PAIR_STATE_LAST || (kind != PAIR_KIND_CABLE && kind != PAIR_KIND_WIRELESS))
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
    if (state == PAIR_STATE_RESET)
        reset_current_pairing();
    else if (state == PAIR_STATE_LINKED && kind != PAIR_KIND_CABLE)
        mark_paired();
    request_pairing(kind == PAIR_KIND_CABLE ? TRANSPORT_CABLE : TRANSPORT_WIRELESS, state);
}

static bool direct_mode(const DeviceStatus *s)
{
    return on_dongle(s->mode);
}

static uint8_t display_transport(const DeviceStatus *s)
{
    if (direct_mode(s) && (!s->transport || companion_mode() == 2))
        return 0;
    return s->transport;
}

static uint8_t transport_icon(void)
{
    const DeviceStatus *s = device_status();
    uint8_t transport = display_transport(s);
    uint8_t group = 0x10;
    if (transport)
        group = direct_mode(s) ? 0x20 : 0x30;
    uint8_t index = s->mode - 3;
    return group | (index < 4 ? button_leds[index] : 1);
}

static uint8_t link_icon(const DeviceStatus *s)
{
    uint8_t transport = display_transport(s);
    if (!transport && on_dongle(s->mode))
        return 1;
    return s->link;
}

static uint8_t board_indicator(void)
{
    const DeviceStatus *s = device_status();
    if (s->resume == 1)
        return 0;
    if (!s->active && (s->charging || s->cable))
        return 0;
    if (display_set && forced && display_mode == DISPLAY_TRANSITION)
        return 1;
    if (link_icon(s) == 1 || (direct_mode(s) && companion_mode() == 2))
        return 1;
    if (!s->transport)
        return 1;
    /* The remote path samples the power flags again after querying the board. */
    if (!s->active && (s->charging || s->cable))
        return 0;
    return 1;
}

static uint8_t battery_icon(void)
{
    const DeviceStatus *s = device_status();
    uint8_t power = s->charging;
    uint8_t remote = companion_power();
    uint8_t level = s->percent & 15;
    if (s->resume != 1 && s->active && s->transport != TRANSPORT_INJECTED)
        power = 0;
    else if (remote == 1 || remote == 2)
        power = remote;
    power &= 15;
    if (!device_status()->battery_level && power == 0)
        level = 2;
    return power << 4 | level;
}

static void update_display(uint8_t force)
{
    BoardDisplay state;
    state.transport = transport_icon();
    state.link = link_icon(device_status());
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
    const DeviceStatus *s = device_status();
    if (s->mode == CONNECTION_DONGLE || s->mode == CONNECTION_BLUETOOTH) {
        uint8_t transport = display_transport(s);
        if (!transport)
            return 0;
    }
    return 1;
}

/* Send the output, if there is one, and read the board's report. A failure
 * also makes the next pass send the display again. */
static bool exchange(const CompanionOutput *output, BoardReport *report)
{
    monitor_sent(0);
    if (!board_exchange(output, report, slow_receive())) {
        monitor_error(0, 2);
        display_valid = 0;
        return false;
    }
    monitor_received(0);
    return true;
}

static int poll_board(WakeReport *wake)
{
    BoardReport report;
    if (!exchange(NULL, &report))
        return 0;
    handle_pairing_code(report.pairing);
    wake->status = report.status;
    wake->active = board_indicator();
    wake->power = report.power;
    wake->link = report.link;
    for (unsigned i = 0; i < 4; ++i)
        wake->buttons[i] = report.buttons[i];
    return 1;
}

int display_event_pending(void)
{
    return events.count != 0;
}

int take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length)
{
    if (!events.count)
        return 0;
    const DisplayEvent *event = &events.queue[events.head];
    *type = event->type;
    *length = event->length;
    if (data && capacity)
        memcpy(data, event->data, capacity < event->length ? capacity : event->length);
    events.head = (events.head + 1) % EVENT_CAPACITY;
    --events.count;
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
    for (uint8_t i = 0; i < WAKE_POLLS; ++i) {
        ok = poll_board(&wake);
        if (!ok)
            return 0;
        if (wake.power || wake.link) {
            companion_status(wake.active, wake.power, wake.link);
            return 0;
        }
        delay_ms(POLL_INTERVAL_MS);
    }
    return ok;
}

/* A forced DISPLAY_TRANSITION also keeps the board's indicator on, see
 * board_indicator(). */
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

static int probe(uint8_t *version)
{
    const DeviceInfo *info = device_info();
    return board_version(info->main_version, version, info->model);
}

int startup_indicator(void)
{
    {
        uint8_t version[2] = {1, 0};
        for (uint8_t i = 0; i < STARTUP_PROBES; ++i) {
            if (probe(version)) {
                set_board_version(version);
                break;
            }
            delay_ms(PROBE_INTERVAL_MS);
        }
    }
    update_display(1);
    uint16_t last = 0xffff;
    uint8_t matches = 0;
    WakeReport wake;
    for (uint8_t i = 0; i < STARTUP_POLLS; ++i) {
        int ok = poll_board(&wake);
        if (!ok) {
            delay_ms(POLL_INTERVAL_MS);
            continue;
        }
        uint16_t key = wake.active << 8 | (wake.power & 15) << 4 | (wake.link & 15);
        if (key == last) {
            if (++matches >= STARTUP_MATCHES) {
                companion_status(wake.active, wake.power, wake.link);
                return ok;
            }
        } else {
            matches = 0;
        }
        last = key;
        delay_ms(POLL_INTERVAL_MS);
    }
    return 0;
}

void request_pairing_display(void)
{
    if (!pairing_requested && !pairing_wait)
        pairing_requested = 1;
}

static int select_board(uint8_t mode, uint8_t action)
{
    const DeviceInfo *info = device_info();
    return board_select(mode, action, &info->serial, sizeof info->serial);
}

static int read_board_version(void)
{
    uint8_t version[2];
    int ok = probe(version);
    if (ok)
        set_board_version(version);
    return ok;
}

static bool wants_pairing(const DeviceStatus *s, uint8_t mode)
{
    return s->mode == mode && mode_pairing(s->mode) == PAIR_REQUESTED;
}

static bool match_pairing(void)
{
    const DeviceStatus *s = device_status();
    switch (output_mode) {
        case OUTPUT_BLUETOOTH:
            return wants_pairing(s, CONNECTION_BLUETOOTH);
        case OUTPUT_SWITCH:
            return wants_pairing(s, CONNECTION_SWITCH);
        case OUTPUT_FLASHPLAY:
            return wants_pairing(s, CONNECTION_FLASHPLAY);
        default:
            return false;
    }
}

static void wait_for_pairing(void)
{
    uint32_t now = ticks();
    pairing_wait = 1;
    pairing_start_ms = now;
    last_probe = now;
}

static inline void finish_output(uint8_t mode, uint8_t group)
{
    output_mode = mode;
    allow_pairing = mode != OUTPUT_WIRED;
    pairing_seen = 0;
    display_valid = 0;
    if (match_pairing()) {
        select_board(group, BOARD_PAIR);
        wait_for_pairing();
    } else {
        select_board(group, BOARD_CONNECT);
    }
}

static void probe_output(uint8_t mode, uint8_t group, uint16_t attempts)
{
    for (uint16_t i = 0; i < attempts; ++i) {
        if (read_board_version()) {
            finish_output(mode, group);
            return;
        }
        delay_ms(PROBE_INTERVAL_MS);
    }
    /* A version timeout does not cancel the mode change. */
    finish_output(mode, group);
}

/* set_pin_mode() values. */
enum { PINS_SLEEP, PINS_IDLE };

/* What the pins are set to before the board is switched on for an output.
 * The power mode goes to set_power_mode(); what its two values mean to the
 * board is not known. */
static const struct {
    uint8_t power_mode, pin_mode;
} output_setup[] = {
    [OUTPUT_BLUETOOTH] = {3, PINS_IDLE},
    [OUTPUT_BLUETOOTH_ALIAS] = {3, PINS_IDLE},
    [OUTPUT_SWITCH] = {3, PINS_IDLE},
    [OUTPUT_FLASHPLAY] = {0, PINS_IDLE},
    [OUTPUT_WIRED] = {0, PINS_SLEEP},
    [OUTPUT_SHUTDOWN] = {3, PINS_IDLE}, /* leaves the pins as they are */
};

/* The group the board is told to select for an output other than OUTPUT_OFF. */
static uint8_t output_group(uint8_t mode)
{
    return strip_leds[mode - 1];
}

static void begin_shutdown(void)
{
    uint32_t now = ticks();
    shutdown_retries = SHUTDOWN_RETRIES;
    shutdown_start = now;
    last_off = now;
    last_version = now;
    shutdown_stage = SHUTDOWN_SETTLE;
}

static void reset_display(uint8_t mode)
{
    set_power_mode(output_setup[mode].power_mode);

    if (mode == OUTPUT_SHUTDOWN) {
        set_board_power(1);
        output_mode = mode;
        begin_shutdown();
        return;
    }

    set_board_power(0);
    delay_ms(POWER_OFF_MS);
    set_pin_mode(output_setup[mode].pin_mode);
    set_board_power(1);
    delay_ms(POWER_ON_MS);
    probe_output(mode, output_group(mode), OUTPUT_PROBES);
}

void select_output(uint8_t mode)
{
    if (mode > OUTPUT_SHUTDOWN)
        return;
    if (mode == OUTPUT_OFF) {
        pairing_requested = 0;
        pairing_wait = 0;
        allow_pairing = 0;
        pairing_seen = 0;
        events.head = 0;
        events.tail = 0;
        events.count = 0;
        output_mode = OUTPUT_OFF;
        set_board_power(0);
        display_valid = 0;
        return;
    }

    reset_display(mode);
}

int send_animation(const void *data, uint16_t length)
{
    if (!data || !length || length > sizeof upload.animation)
        return 0;
    memcpy(upload.animation, data, length);
    upload.animation_size = length;
    upload.animation_pending = 1;
    return 1;
}

int send_colors(const void *data, uint16_t length)
{
    if (!data || !length || length > sizeof upload.colors)
        return 0;
    memcpy(upload.colors, data, length);
    upload.colors_size = length;
    upload.colors_pending = 1;
    return 1;
}

static bool take_output(Inputs *inputs, CompanionOutput *output)
{
    bool ready = inputs->output_ready;
    if (ready) {
        memcpy(output, &inputs->output, sizeof inputs->output);
        inputs->output_ready = 0;
    }
    return ready;
}

static bool tick_pairing(void)
{
    uint32_t now = ticks();
    uint32_t elapsed = now - pairing_start_ms;
    uint8_t version[2];
    if (elapsed >= PAIRING_TIMEOUT_MS)
        return true;
    if (elapsed >= PAIRING_QUIET_MS && now - last_probe >= PROBE_INTERVAL_MS) {
        last_probe = now;
        return probe(version) != 0;
    }
    return false;
}

/* Queue an event without data; a full queue drops it. */
static void push_event(uint8_t type)
{
    if (events.count >= EVENT_CAPACITY)
        return;
    events.queue[events.tail].type = type;
    events.queue[events.tail].length = 0;
    events.tail = (events.tail + 1) % EVENT_CAPACITY;
    ++events.count;
}

static void poll_shutdown(void)
{
    if (shutdown_stage == SHUTDOWN_IDLE)
        return;
    if (shutdown_stage == SHUTDOWN_SETTLE) {
        if (ticks() - shutdown_start < SHUTDOWN_SETTLE_MS)
            return;
        shutdown_stage = SHUTDOWN_SWITCH_OFF;
    }
    if (shutdown_stage == SHUTDOWN_SWITCH_OFF) {
        uint32_t now = ticks();
        if (now - last_off < SHUTDOWN_INTERVAL_MS)
            return;
        last_off = now;
        if (shutdown_retries && !select_board(output_group(OUTPUT_SHUTDOWN), BOARD_OFF))
            --shutdown_retries;
        else
            shutdown_stage = SHUTDOWN_CONFIRM;
    } else {
        uint32_t now = ticks();
        if (now - last_version < SHUTDOWN_INTERVAL_MS)
            return;
        last_version = now;
        uint8_t version[2];
        if (probe(version)) {
            shutdown_stage = SHUTDOWN_IDLE;
            push_event(DISPLAY_EVENT_SHUTDOWN);
        }
    }
}

static void finish_upload(int ok)
{
    if (!ok) {
        monitor_error(0, 2);
    } else {
        monitor_sent(0);
        monitor_received(0);
    }
}

static inline void update_feedback(CompanionInput *input, CompanionFeedback feedback)
{
    if (!input)
        return;
    uint8_t enabled = 0;
    if (output_mode >= OUTPUT_BLUETOOTH && output_mode <= OUTPUT_SWITCH) {
        enabled = 1;
        if (device_status()->flags || power_state() == DEVICE_STANDBY)
            feedback = (CompanionFeedback){0};
    } else {
        feedback = (CompanionFeedback){0};
    }
    input->feedback_enabled = enabled;
    input->feedback = feedback;
}

static uint8_t exchange_input(Inputs *inputs)
{
    CompanionInput *input = &inputs->companion;
    CompanionOutput packet;
    const CompanionOutput *out = take_output(inputs, &packet) ? &packet : NULL;
    BoardReport report;
    if (!exchange(out, &report))
        return 0;
    handle_pairing_code(report.pairing);
    memcpy(input->buttons, report.buttons, sizeof input->buttons);
    input->power = report.power;
    input->link = report.link;
    input->status = report.status;
    input->active = board_indicator();
    update_feedback(input, report.feedback);
    return 1;
}

static bool wait_active(void)
{
    if (pairing_wait == 1)
        return true;
    return false;
}

static bool service_pairing(void)
{
    if (pairing_requested) {
        pairing_requested = 0;
        display_valid = 0;
        board_pair(BOARD_PAIR);
        wait_for_pairing();
        return true;
    }
    if (wait_active()) {
        if (tick_pairing())
            pairing_wait = 0;
        return true;
    }
    return false;
}

static bool process_uploads(void)
{
    poll_shutdown();
    if (upload.animation_pending) {
        upload.animation_pending = 0;
        finish_upload(upload_animation(upload.animation, upload.animation_size));
        return true;
    }
    if (upload.colors_pending) {
        upload.colors_pending = 0;
        finish_upload(upload_colors(upload.colors, upload.colors_size));
        return true;
    }
    return false;
}

void lights_update(Inputs *inputs)
{
    CompanionInput *input = inputs ? &inputs->companion : NULL;
    update_feedback(input, (CompanionFeedback){0});

    if (service_pairing() || process_uploads()) {
        if (input)
            input->valid = 0;
        return;
    }
    if (input)
        input->valid = 0;
    update_display(0);
    if (!input)
        return;
    input->valid = exchange_input(inputs);
}
