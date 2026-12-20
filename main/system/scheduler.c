#include "system/scheduler.h"
#include "mapping/mapping.h"
#include "system/input_step.h"
#include "system/shortcut_actions.h"
#include "driver/board.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/power.h"
#include "system/power_modes.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/state.h"
#include "driver/timebase.h"
#include "driver/monitor.h"
#include "haptics/engine.h"
#include "haptics/motor.h"
#include "input/calibration.h"
#include "input/inputs.h"
#include "display/display.h"
#include "display/indication.h"
#include "mapping/curves.h"
#include "protocol/companion.h"
#include "protocol/controller.h"
#include "protocol/dock.h"
#include "protocol/legacy.h"
#include "protocol/transport.h"

static uint8_t stage;
static uint8_t previous_stage;
static uint8_t power_sequence;
static volatile uint16_t *pending;
static uint8_t *flag_5ms, *flag_10ms;
static Inputs inputs;
static uint32_t uptime;

/* The sticks follow two settings that calibration does not own. */
static void calibrate(uint16_t elapsed)
{
    CalibrationOptions options = {
        .auto_center = settings()->global.auto_center,
        .clamp_left = curves.left.options.clamp,
        .clamp_right = curves.right.options.clamp,
    };
    calibration_update(elapsed, &inputs, &options);
}

/* One function per state follows. Each lists every call of its pass in the
 * order the state needs, so a state is read without the others. */

/* STATE_RUN and STATE_RUN_ALT: the host protocol builds the reports here. */
static void run_wired(uint16_t elapsed)
{
    process_inputs(&inputs);
    calibrate(elapsed);
    shortcuts_step(elapsed, &inputs);
    mapping_update(elapsed, &inputs);
    haptics_update(&inputs, elapsed, device_status()->active);
    save_inputs(&inputs);
    protocol_update(&inputs);
    reports_update();
    feedback_update(elapsed);
    indication_update(elapsed);
    device_update(&inputs);
    power_update(&inputs);
    sequence_update();
}

/* The radio module builds the reports, so the inputs go to it instead of the
 * host protocol. */
static void run_companion(uint16_t elapsed)
{
    process_inputs(&inputs);
    calibrate(elapsed);
    shortcuts_step(elapsed, &inputs);
    mapping_update(elapsed, &inputs);
    haptics_update(&inputs, elapsed, device_status()->active);
    save_inputs(&inputs);
    companion_reports_update(&inputs);
    feedback_update(elapsed);
    indication_update(elapsed);
    device_update(&inputs);
    power_update(&inputs);
    sequence_update();
}

/* As run_companion(), without the mapping and the haptics. */
static void run_raw(uint16_t elapsed)
{
    process_inputs(&inputs);
    calibrate(elapsed);
    shortcuts_step(elapsed, &inputs);
    save_inputs(&inputs);
    companion_reports_update(&inputs);
    feedback_update(elapsed);
    indication_update(elapsed);
    device_update(&inputs);
    power_update(&inputs);
    sequence_update();
}

static void run_factory(uint16_t elapsed)
{
    process_inputs(&inputs);
    calibrate(elapsed);
    shortcuts_step(elapsed, &inputs);
    test_update(elapsed, &inputs);
    save_inputs(&inputs);
    protocol_update(&inputs);
    haptics_update(&inputs, elapsed, device_status()->active);
    indication_update(elapsed);
    reports_update();
    device_update(&inputs);
    power_update(&inputs);
}

static void run_sleep(uint16_t elapsed)
{
    process_inputs(&inputs);
    save_inputs(&inputs);
    device_update(&inputs);
    power_update(&inputs);
    feedback_update(elapsed);
    indication_update(elapsed);
}

/* The service sequence says which reports still go out while it runs. */
static void run_sequence(void)
{
    device_update(&inputs);
    power_update(&inputs);
    sequence_update();
    uint8_t outputs = sequence_outputs();
    if (outputs & 2) {
        protocol_update(&inputs);
        reports_update();
    }
    if (outputs & 8)
        reports_update();
    if (outputs & 4)
        companion_reports_update(&inputs);
}

void set_startup_stage(uint8_t next)
{
    stage = next;
    power_sequence = 0;
    status_stage(next);
}

void start_power_sequence(uint8_t next, uint8_t sequence)
{
    stage = next;
    power_sequence = sequence;
    status_stage(next);
}

uint8_t startup_stage(void)
{
    return stage;
}

void scheduler_bind(void)
{
    pending = &timebase.elapsed;
    flag_5ms = &timebase.ms5;
    flag_10ms = &timebase.ms10;
    monitor_init();
    monitor_mode(1);
    load_settings();
}

static void apply_stage(uint8_t old, uint8_t now)
{
    if (old == STAGE_FACTORY && now != STAGE_FACTORY)
        test_end();
    if (old == STAGE_SEQUENCE && now != STAGE_SEQUENCE)
        sequence_end();
    switch (now) {
        case STAGE_NORMAL:
            power_normal();
            break;
        case STAGE_SEQUENCE:
            sequence_begin(power_sequence);
            break;
        case STAGE_FACTORY:
            test_begin();
            break;
        default:
            break;
    }
    previous_stage = stage;
}

void scheduler_step(void)
{
    watchdog_feed();
    inputs.changed = 0;
    if (stage != previous_stage)
        apply_stage(previous_stage, stage);

    if (*pending) {
        uint16_t elapsed = *pending;
        if (elapsed > 200)
            elapsed = 200;
        *pending = 0;
        uptime += elapsed;
        monitor_update(uptime);
        update_state();
        if (current_state() != STATE_BOOT && current_state() != STATE_READY) {
            check_link();
            lights_update(&inputs);
            imu_sample(&inputs);
            controls_sample(&inputs);
        }

        switch (current_state()) {
            case STATE_BOOT:
                device_update(&inputs);
                break;
            case STATE_FACTORY:
                run_factory(elapsed);
                break;
            case STATE_SEQUENCE:
                run_sequence();
                break;
            case STATE_SLEEP:
                run_sleep(elapsed);
                break;
            case STATE_READY:
                power_idle();
                break;
            case STATE_RUN:
            case STATE_RUN_ALT:
                run_wired(elapsed);
                break;
            case STATE_COMPANION:
                run_companion(elapsed);
                break;
            case STATE_RAW:
                run_raw(elapsed);
                break;
            default:
                break;
        }
    }

    if (*flag_5ms)
        *flag_5ms = 0;
    if (*flag_10ms)
        *flag_10ms = 0;
}

void scheduler_run(void)
{
    for (;;)
        scheduler_step();
}
