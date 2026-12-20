#include "system/scheduler.h"
#include "system/board.h"
#include "system/device.h"
#include "system/factory.h"
#include "system/power.h"
#include "system/power_modes.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/state.h"
#include "system/timebase.h"
#include "driver/monitor.h"
#include "haptics/engine.h"
#include "haptics/motor.h"
#include "input/inputs.h"
#include "lighting/display.h"
#include "lighting/indication.h"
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

static void run_gamepad(uint16_t elapsed, int companion, int raw)
{
    process_inputs(&inputs);
    calibration_update(elapsed, &inputs);
    shortcuts_update(elapsed, &inputs);
    if (!raw) {
        mapping_update(elapsed, &inputs);
        haptics_update(&inputs, elapsed);
    }
    save_inputs(&inputs);
    if (companion) {
        companion_reports_update(&inputs);
    } else {
        protocol_update(&inputs);
        reports_update(elapsed);
    }
    feedback_update(elapsed);
    indication_update(elapsed);
    device_update(&inputs);
    power_update(&inputs);
    boot_poll();
    sequence_update(&inputs);
    motor_update(elapsed);
}

void set_startup_stage(uint8_t next)
{
    stage = next;
    power_sequence = 0;
    status_startup(next);
}

void start_power_sequence(uint8_t next, uint8_t sequence)
{
    stage = next;
    power_sequence = sequence;
    status_startup(next);
}

uint8_t startup_stage(void)
{
    return stage;
}

void scheduler_init(void) {}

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
                process_inputs(&inputs);
                calibration_update(elapsed, &inputs);
                shortcuts_update(elapsed, &inputs);
                test_update(elapsed, &inputs);
                save_inputs(&inputs);
                protocol_update(&inputs);
                haptics_update(&inputs, elapsed);
                indication_update(elapsed);
                reports_update(elapsed);
                device_update(&inputs);
                power_update(&inputs);
                boot_poll();
                break;
            case STATE_SEQUENCE: {
                device_update(&inputs);
                power_update(&inputs);
                sequence_update(&inputs);
                uint8_t outputs = sequence_outputs();
                if (outputs & 2) {
                    protocol_update(&inputs);
                    reports_update(elapsed);
                }
                if (outputs & 8)
                    reports_update(elapsed);
                if (outputs & 4)
                    companion_reports_update(&inputs);
                break;
            }
            case STATE_SLEEP:
                process_inputs(&inputs);
                save_inputs(&inputs);
                device_update(&inputs);
                power_update(&inputs);
                feedback_update(elapsed);
                indication_update(elapsed);
                break;
            case STATE_READY:
                power_idle();
                break;
            case STATE_RUN:
                run_gamepad(elapsed, 0, 0);
                break;
            case STATE_RUN_ALT:
                run_gamepad(elapsed, 0, 0);
                break;
            case STATE_COMPANION:
                run_gamepad(elapsed, 1, 0);
                break;
            case STATE_RAW:
                run_gamepad(elapsed, 1, 1);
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
