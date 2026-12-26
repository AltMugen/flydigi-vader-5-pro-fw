#include "control/scheduler.h"
#include "base/ram_code.h"
#include "display/indication.h"
#include "display/link.h"
#include "driver/hardware.h"
#include "driver/timebase.h"
#include "haptics/haptics.h"
#include "haptics/source_policy.h"
#include "input/activity.h"
#include "input/axes.h"
#include "input/calibration_session.h"
#include "input/motion.h"
#include "input/sample.h"
#include "mapping/mapping.h"
#include "protocol/companion.h"
#include "protocol/dock.h"
#include "protocol/input_snapshot.h"
#include "protocol/link_monitor.h"
#include "protocol/protocol.h"
#include "protocol/transport.h"
#include "control/factory_test.h"
#include "control/input_step.h"
#include "control/link_watch.h"
#include "control/power_requests.h"
#include "control/power_state.h"
#include "control/service_sequence.h"
#include "control/shortcut_actions.h"
#include "control/stage_change.h"
#include "control/state.h"
#include "system/device.h"
#include "system/pass_timing.h"
#ifdef F5_DYNAMIC_LIGHTING
#include "display/dynamic_lighting.h"
#endif
#include "system/settings.h"
#include "system/status.h"
#include <stddef.h>
#ifdef PASS_TIMING
#include "driver/cycle_counter.h"
#include <string.h>
#endif

enum {
    /* A pass that took longer counts as this long. */
    LONGEST_PASS_MS = 200,
};

static struct {
    /* What the pass has read and worked out, handed from step to step. */
    Inputs inputs;
    /* Milliseconds the scheduler has run, for the link monitor. */
    uint32_t uptime_ms;
} scheduler;

#ifdef PASS_TIMING
/* The pass that runs: the counter when its last step ended, and the counts of
 * each step so far. */
static struct {
    uint32_t last;
    uint32_t spent[STEP_COUNT];
} pass;
#endif

/* Ends a step of the pass: the time since the last one ended is this step's.
 * Does nothing but in an image built with PASS_TIMING=1. */
static void step_done(PassStep step)
{
#ifdef PASS_TIMING
    uint32_t now = cycle_counter_read();
    pass.spent[step] += now - pass.last;
    pass.last = now;
#else
    (void)step;
#endif
}

/* Turns the readings into positions and rates. The steps depend on their
 * order: a request decides whether a calibration session runs, that decides
 * how the axes are treated, and activity looks at the axes' result. */
static RAM_CODE void update_controls(Inputs *inputs, uint16_t elapsed)
{
    const RawSample *raw = &inputs->raw;
    Controls *controls = &inputs->controls;

    calibration_handle_requests();
    if (raw->axes_valid) {
        AxisOptions options = {
            .auto_center = settings()->global.auto_center,
            .clamp_left = mapping_clamps_stick(LEFT),
            .clamp_right = mapping_clamps_stick(RIGHT),
            .calibrating = calibration_active(),
        };
        axes_update(elapsed, &raw->axes, &options, controls);
    }
    controls->imu_valid = raw->imu_valid && motion_update(elapsed, raw->gyro, raw->accel, controls);
    inputs->changed = activity_detect(controls);
    calibration_track(elapsed, raw->axes_valid ? &raw->axes : NULL);
}

/* One function per state follows. Each lists every call of its pass in the
 * order the state needs, so a state is read without the others. What follows
 * the last step_done() of a pass counts as STEP_OTHER. */

/* STATE_RUN and STATE_RUN_WIRELESS: the host protocol builds the reports here. */
static void run_wired(Inputs *inputs, uint16_t elapsed)
{
    process_inputs(inputs);
    update_controls(inputs, elapsed);
    shortcuts_step(elapsed, &inputs->controls, inputs->switches.mode);
    step_done(STEP_INPUT);
    mapping_update(elapsed, &inputs->companion, &inputs->feedback, &inputs->controls,
                   haptic_source_policy());
    step_done(STEP_MAPPING);
    haptics_update(&inputs->controls, &inputs->feedback, elapsed, device_status()->active);
    step_done(STEP_HAPTICS);
    save_inputs(inputs);
    protocol_update(inputs);
    transport_update();
    step_done(STEP_REPORTS);
    dock_update(elapsed);
    step_done(STEP_DOCK);
    indication_update(elapsed);
    step_done(STEP_LIGHTS);
    device_update(inputs);
    power_update(inputs);
    sequence_update();
}

/* The radio module builds the reports, so the inputs go to it instead of the
 * host protocol. */
static void run_companion(Inputs *inputs, uint16_t elapsed)
{
    process_inputs(inputs);
    update_controls(inputs, elapsed);
    shortcuts_step(elapsed, &inputs->controls, inputs->switches.mode);
    step_done(STEP_INPUT);
    mapping_update(elapsed, &inputs->companion, &inputs->feedback, &inputs->controls,
                   haptic_source_policy());
    step_done(STEP_MAPPING);
    haptics_update(&inputs->controls, &inputs->feedback, elapsed, device_status()->active);
    step_done(STEP_HAPTICS);
    save_inputs(inputs);
    companion_reports_update(inputs);
    step_done(STEP_REPORTS);
    dock_update(elapsed);
    step_done(STEP_DOCK);
    indication_update(elapsed);
    step_done(STEP_LIGHTS);
    device_update(inputs);
    power_update(inputs);
    sequence_update();
}

/* As run_companion(), without the mapping and the haptics. */
static void run_raw(Inputs *inputs, uint16_t elapsed)
{
    process_inputs(inputs);
    update_controls(inputs, elapsed);
    shortcuts_step(elapsed, &inputs->controls, inputs->switches.mode);
    step_done(STEP_INPUT);
    save_inputs(inputs);
    companion_reports_update(inputs);
    step_done(STEP_REPORTS);
    dock_update(elapsed);
    step_done(STEP_DOCK);
    indication_update(elapsed);
    step_done(STEP_LIGHTS);
    device_update(inputs);
    power_update(inputs);
    sequence_update();
}

static void run_factory(Inputs *inputs, uint16_t elapsed)
{
    process_inputs(inputs);
    update_controls(inputs, elapsed);
    shortcuts_step(elapsed, &inputs->controls, inputs->switches.mode);
    step_done(STEP_INPUT);
    factory_update(elapsed, inputs);
    step_done(STEP_OTHER);
    save_inputs(inputs);
    protocol_update(inputs);
    step_done(STEP_REPORTS);
    haptics_update(&inputs->controls, &inputs->feedback, elapsed, device_status()->active);
    step_done(STEP_HAPTICS);
    indication_update(elapsed);
    step_done(STEP_LIGHTS);
    transport_update();
    step_done(STEP_REPORTS);
    device_update(inputs);
    power_update(inputs);
}

static void run_sleep(Inputs *inputs, uint16_t elapsed)
{
    process_inputs(inputs);
    step_done(STEP_INPUT);
    save_inputs(inputs);
    step_done(STEP_REPORTS);
    device_update(inputs);
    power_update(inputs);
    step_done(STEP_OTHER);
    dock_update(elapsed);
    step_done(STEP_DOCK);
    indication_update(elapsed);
    step_done(STEP_LIGHTS);
}

/* The service sequence says which reports still go out while it runs. */
static void run_sequence(Inputs *inputs)
{
    device_update(inputs);
    power_update(inputs);
    sequence_update();
    uint8_t outputs = sequence_outputs();
    step_done(STEP_OTHER);
    if (outputs & SEQUENCE_KEEPS_PROTOCOL) {
        protocol_update(inputs);
        transport_update();
    }
    if (outputs & SEQUENCE_KEEPS_REPORTS)
        transport_update();
    if (outputs & SEQUENCE_KEEPS_COMPANION)
        companion_reports_update(inputs);
    step_done(STEP_REPORTS);
}

/* Reads the display board, the motion sensor, the axes and the switches. */
static void sample_board(Inputs *inputs)
{
    /* Read the IMU before the SI exchange on the shared SPI bus.
     * Keep each sensor contribution in the existing timing bucket. */
    imu_sample(inputs->raw.gyro, inputs->raw.accel);
    inputs->raw.imu_valid = 1;
    step_done(STEP_SENSORS);
    display_poll(inputs);
    step_done(STEP_BOARD);
    controls_sample(&inputs->raw.axes, &inputs->switches, &inputs->companion, &inputs->controls);
    step_done(STEP_SENSORS);
}

/* Runs the pass of the state. Not every state has one. */
static void run_state(Inputs *inputs, uint16_t elapsed)
{
    switch (current_state()) {
        case STATE_BOOT:
            device_update(inputs);
            break;
        case STATE_FACTORY:
            run_factory(inputs, elapsed);
            break;
        case STATE_SEQUENCE:
            run_sequence(inputs);
            break;
        case STATE_SLEEP:
            run_sleep(inputs, elapsed);
            break;
        case STATE_READY:
            /* All that is left of power_update() while nothing else runs. */
            process_power_requests();
            break;
        case STATE_RUN:
        case STATE_RUN_WIRELESS:
            run_wired(inputs, elapsed);
            break;
        case STATE_COMPANION:
            run_companion(inputs, elapsed);
            break;
        case STATE_RAW:
            run_raw(inputs, elapsed);
            break;
        default:
            break;
    }
}

void scheduler_bind(void)
{
    monitor_init();
    monitor_mode(MONITOR_COUNTING);
    load_settings();
#ifdef PASS_TIMING
    pass_timing_start(cycle_counter_init());
#endif
}

RAM_CODE void scheduler_step(void)
{
#ifdef PASS_TIMING
    memset(pass.spent, 0, sizeof pass.spent);
    pass.last = cycle_counter_read();
#endif
    Inputs *inputs = &scheduler.inputs;
    watchdog_feed();
    inputs->changed = 0;
    stage_update();

    uint16_t elapsed = timebase_take_elapsed();
    if (elapsed) {
        if (elapsed > LONGEST_PASS_MS)
            elapsed = LONGEST_PASS_MS;
        scheduler.uptime_ms += elapsed;
        monitor_update(scheduler.uptime_ms);
        update_state();
        if (current_state() != STATE_BOOT && current_state() != STATE_READY) {
            link_watch_update();
            step_done(STEP_OTHER);
            sample_board(inputs);
        }

        run_state(inputs, elapsed);
#ifdef F5_DYNAMIC_LIGHTING
        step_done(STEP_OTHER);
        dynamic_lighting_update(inputs, elapsed);
        step_done(STEP_LIGHTS);
#endif
    }

    /* Nothing runs at these rates; the factory image lowers the flags too. */
    timebase_take(TIMEBASE_5MS);
    timebase_take(TIMEBASE_10MS);
#ifdef PASS_TIMING
    /* A pass with nothing to do is only the loop going round. */
    if (elapsed) {
        step_done(STEP_OTHER);
        pass_timing_record(current_state(), pass.spent);
    }
#endif
}

void scheduler_run(void)
{
    for (;;)
        scheduler_step();
}
