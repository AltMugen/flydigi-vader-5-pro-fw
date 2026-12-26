#include "display/link.h"
#include "base/clock.h"
#include "base/ram_code.h"
#include "display/board_client.h"
#include "display/board_output.h"
#include "display/board_pairing.h"
#include "display/display.h"
#include "display/icons.h"
#include "protocol/link_monitor.h"
#include "system/companion_power.h"
#include "system/device.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "system/dynamic_lighting.h"
#endif
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

/* What a poll of the board tells the boot code. */
typedef struct {
    uint8_t status;
    bool active;
    uint8_t power;
    uint8_t link; /* a CompanionLink */
    uint8_t buttons[4];
} WakeReport;

enum {
    POLL_INTERVAL_MS = 20, /* between two reads of the board's report */
    WAKE_POLLS = 10,
    STARTUP_PROBES = 30,
    STARTUP_POLLS = 30,
    STARTUP_MATCHES = 5 /* equal reports in a row before the state is taken */
};

/* One animation and one set of colours waiting for the board. send_*()
 * copies the data in, display_poll() sends one of them per pass. */
static struct {
    bool animation_pending;
    uint16_t animation_size;
    uint8_t animation[500];
    bool colors_pending;
#ifdef F5_DYNAMIC_LIGHTING
    uint8_t rgb_index;
#endif
    uint16_t colors_size;
    uint8_t colors[100];
} upload;

/* Whether the board is given the slow receive: always, except on the dongle
 * or Bluetooth position while the display stands for no transport. */
static bool slow_receive(void)
{
    const DeviceStatus *s = device_status();
    if (s->mode == CONNECTION_DONGLE || s->mode == CONNECTION_BLUETOOTH) {
        if (icons_transport(s, companion_mode()) == TRANSPORT_CABLE)
            return false;
    }
    return true;
}

/* Send the output, if there is one, and read the board's report. A failure
 * also makes the next pass send the display again. */
static RAM_CODE bool exchange(const CompanionOutput *output, BoardReport *report)
{
    monitor_sent(MONITOR_DISPLAY);
    if (!board_exchange(output, report, slow_receive())) {
        monitor_error(MONITOR_DISPLAY);
        display_invalidate();
        return false;
    }
    monitor_received(MONITOR_DISPLAY);
    return true;
}

static bool poll_board(WakeReport *wake)
{
    BoardReport report;
    if (!exchange(NULL, &report))
        return false;
    handle_pairing_code(report.pairing);
    wake->status = report.status;
    wake->active = board_indicator();
    wake->power = report.power;
    wake->link = report.link;
    memcpy(wake->buttons, report.buttons, sizeof wake->buttons);
    return true;
}

bool check_wake_input(void)
{
    WakeReport wake;
    bool ok;
    for (uint8_t i = 0; i < WAKE_POLLS; ++i) {
        ok = poll_board(&wake);
        if (!ok)
            return false;
        if (wake.power || wake.link) {
            companion_status(wake.active, wake.power, wake.link);
            return false;
        }
        delay_ms(POLL_INTERVAL_MS);
    }
    return ok;
}

bool link_probe(uint8_t *version)
{
    const DeviceInfo *info = device_info();
    return board_version(info->main_version, version, info->model);
}

bool startup_indicator(void)
{
    {
        uint8_t version[2] = {1, 0};
        for (uint8_t i = 0; i < STARTUP_PROBES; ++i) {
            if (link_probe(version)) {
                set_board_version(version);
                break;
            }
            delay_ms(PROBE_INTERVAL_MS);
        }
    }
    update_display(true);
    uint16_t last = 0xffff;
    uint8_t matches = 0;
    WakeReport wake;
    for (uint8_t i = 0; i < STARTUP_POLLS; ++i) {
        bool ok = poll_board(&wake);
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
    return false;
}

bool send_animation(const void *data, uint16_t length)
{
    if (!length || length > sizeof upload.animation)
        return false;
    memcpy(upload.animation, data, length);
    upload.animation_size = length;
#ifdef F5_DYNAMIC_LIGHTING
    upload.rgb_index = 0;
#endif
    upload.animation_pending = true;
    return true;
}

bool send_colors(const void *data, uint16_t length)
{
    if (!length || length > sizeof upload.colors)
        return false;
    memcpy(upload.colors, data, length);
    upload.colors_size = length;
#ifdef F5_DYNAMIC_LIGHTING
    upload.rgb_index = 0;
#endif
    upload.colors_pending = true;
    return true;
}

#ifdef F5_DYNAMIC_LIGHTING
bool display_upload_pending(void)
{
    return upload.animation_pending || upload.colors_pending;
}
#endif

static bool take_output(Inputs *inputs, CompanionOutput *output)
{
    bool ready = inputs->output_ready;
    if (ready) {
        memcpy(output, &inputs->output, sizeof inputs->output);
        inputs->output_ready = 0;
    }
    return ready;
}

static void finish_upload(bool ok)
{
    if (!ok) {
        monitor_error(MONITOR_DISPLAY);
    } else {
        monitor_sent(MONITOR_DISPLAY);
        monitor_received(MONITOR_DISPLAY);
    }
}

static inline void update_feedback(CompanionInput *input, CompanionFeedback feedback)
{
    if (!input)
        return;
    uint8_t enabled = 0;
    OutputMode mode = board_output_mode();
    if (mode >= OUTPUT_BLUETOOTH && mode <= OUTPUT_SWITCH) {
        enabled = 1;
        if (device_status()->flags || power_state() == DEVICE_STANDBY)
            feedback = (CompanionFeedback){0};
    } else {
        feedback = (CompanionFeedback){0};
    }
    input->feedback_enabled = enabled;
    input->feedback = feedback;
}

static bool exchange_input(Inputs *inputs)
{
    CompanionInput *input = &inputs->companion;
    CompanionOutput packet;
    const CompanionOutput *out = take_output(inputs, &packet) ? &packet : NULL;
    BoardReport report;
    if (!exchange(out, &report))
        return false;
    handle_pairing_code(report.pairing);
    memcpy(input->buttons, report.buttons, sizeof input->buttons);
    input->power = report.power;
    input->link = report.link;
    input->status = report.status;
    input->active = board_indicator();
    update_feedback(input, report.feedback);
    return true;
}

static bool process_uploads(void)
{
    poll_shutdown();
    if (upload.animation_pending) {
        upload.animation_pending = false;
#ifdef F5_DYNAMIC_LIGHTING
        bool ok = upload_animation(upload.animation, upload.animation_size);
        if (!ok)
            dynamic_lighting_invalidate();
        finish_upload(ok);
#else
        finish_upload(upload_animation(upload.animation, upload.animation_size));
#endif
        return true;
    }
    if (upload.colors_pending) {
        upload.colors_pending = false;
#ifdef F5_DYNAMIC_LIGHTING
        bool ok = upload_colors(upload.colors, upload.colors_size);
        if (!ok)
            dynamic_lighting_invalidate();
        finish_upload(ok);
#else
        finish_upload(upload_colors(upload.colors, upload.colors_size));
#endif
        return true;
    }
    return false;
}

RAM_CODE void display_poll(Inputs *inputs)
{
    /* The boot code passes no inputs: it polls once before the first pass. */
    CompanionInput *input = inputs ? &inputs->companion : NULL;
    update_feedback(input, (CompanionFeedback){0});

#ifdef F5_DYNAMIC_LIGHTING
    bool pairing = board_pairing_service();
    /* Read controls before each chunk. Keep the frame queued until both
     * acknowledgements arrive, so the renderer cannot mix two frames. */
    if (!pairing && input && upload.colors_pending && !upload.animation_pending &&
        dynamic_lighting_streaming() && upload.colors_size == 30) {
        update_display(false);
        input->valid = exchange_input(inputs);
        bool ok = upload_rgb_chunk(upload.colors, upload.rgb_index);
        if (ok && upload.rgb_index == 0) {
            upload.rgb_index = 1;
            return;
        }
        upload.colors_pending = false;
        upload.rgb_index = 0;
        if (!ok)
            dynamic_lighting_invalidate();
        finish_upload(ok);
        return;
    }
    if (pairing || process_uploads()) {
#else
    if (board_pairing_service() || process_uploads()) {
#endif
        if (input)
            input->valid = 0;
        return;
    }
    if (input)
        input->valid = 0;
    update_display(false);
    if (!input)
        return;
    input->valid = exchange_input(inputs);
}
