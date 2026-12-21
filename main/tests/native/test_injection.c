/* The injections of the diagnostic command through inject(): which group and
 * operation calls what with which arguments, the sizes each takes, what it
 * answers and what it turns down. The settings queue is the real one; the
 * rest of the app is stood in for here and writes down what it is asked. */
#include "protocol/injection.h"
#include "base/trace.h"
#include "display/board_pairing.h"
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
#include "system/reboot.h"
#include "system/settings.h"
#include "system/status.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The groups and the size of a reply as the host sees them. */
enum {
    PATCH = 0x01,
    STICK = 0x02,
    CALIBRATION = 0x03,
    MAPPING = 0x04,
    HAPTICS = 0x07,
    EVENT = 0x08,
    STATUS = 0x09,
    POWER = 0x0b,
    PAIRING = 0x0e,
    MODE = 0x10,
    ROOM = 24
};

/* What the stand-ins were asked, one entry after another, each ended by
 * ';'. */
static char calls[2048];
static char traced[128];

static void note(const char *format, ...)
{
    size_t used = strlen(calls);
    va_list args;
    va_start(args, format);
    vsnprintf(calls + used, sizeof calls - used, format, args);
    va_end(args);
    used = strlen(calls);
    assert(used + 1 < sizeof calls);
    calls[used] = ';';
    calls[used + 1] = 0;
}

static bool dry;
static Settings current;
static bool cache_ready;
static uint8_t cache_record[] = {1, 2, 3};
static const char *build = "abc";

bool trace_wanted(TraceFlag flag)
{
    (void)flag;
    return false;
}

uint16_t trace_flags(void)
{
    return 0;
}

void trace_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(traced, sizeof traced, format, args);
    va_end(args);
}

void trace_output(const char *format, ...)
{
    (void)format;
}

void queue_notice(const char *format, ...)
{
    (void)format;
}

void request_pairing_display(void)
{
    note("pairing_display");
}

void set_dry_run(bool enabled)
{
    dry = enabled;
    note("dry_run %u", enabled);
}

bool dry_run(void)
{
    return dry;
}

void output_command(uint8_t command, const uint8_t *data, uint8_t size)
{
    note("output %02x size %u", command, size);
    for (unsigned i = 0; i < size; ++i)
        note("%02x", data[i]);
}

void signal_pairing(void)
{
    note("signal_pairing");
}

void signal_connected(void)
{
    note("signal_connected");
}

void request_haptics_reload(HapticReload group)
{
    note("haptics_reload %u", group);
}

void request_pulse(Pulse pulse)
{
    note("pulse %u %u %u %u %u %u", pulse.type, pulse.left, pulse.right, pulse.on_ms, pulse.off_ms,
         pulse.repeat);
}

bool cache_active(void)
{
    return cache_ready;
}

uint8_t cache_slot(void)
{
    return 2;
}

uint16_t cache_size(void)
{
    return 0x1234;
}

const uint8_t *cache_data(void)
{
    return cache_record;
}

void mapping_enqueue(uint8_t slot, const uint8_t *record, uint16_t size)
{
    note("mapping_enqueue %u %u %u", slot, record == cache_record, size);
}

void mapping_info(MappingInfo *info)
{
    *info = (MappingInfo){.major = 3, .minor = 9, .build = build};
}

void inject_keyboard(const KeyboardMouse *state)
{
    note("keyboard %02x %02x %02x%02x%02x %02x %d %d %d %02x %02x%02x", state->flags,
         state->modifiers, state->keys[0], state->keys[1], state->keys[2], state->mouse_buttons,
         state->dx, state->dy, state->wheel, state->consumer_keys, state->system_bytes[0],
         state->system_bytes[1]);
}

void request_calibration(void)
{
    note("calibration");
}

void request_calibration_end(void)
{
    note("calibration_end");
}

void override_battery(uint16_t mv, bool enabled)
{
    note("battery %u %u", mv, enabled);
}

void override_controls(uint8_t flags, const uint8_t *values, uint8_t size)
{
    note("controls %02x size %u", flags, size);
    for (unsigned i = 0; i < size; ++i)
        note("%02x", values[i]);
}

void clear_overrides(void)
{
    note("clear_overrides");
}

const Settings *settings(void)
{
    return &current;
}

void save_stick_calibration(void)
{
    note("save_calibration");
}

void request_reboot(void)
{
    note("reboot");
}

void status_percent(uint8_t percent)
{
    note("percent %u", percent);
}

void status_extra(uint8_t extra)
{
    note("extra %u", extra);
}

void indicate_scan(void)
{
    note("scan");
}

void indicate_pairing(void)
{
    note("pairing");
}

void indicate_disconnected(void)
{
    note("disconnected");
}

void indicate_connected(void)
{
    note("connected");
}

void post_link_ready(void)
{
    note("link_ready");
}

void indicate_link(void)
{
    note("link");
}

void refresh_indication(void)
{
    note("refresh");
}

void clear_indication(void)
{
    note("clear");
}

void override_indication(DisplayMode mode)
{
    note("override %u", mode);
}

/* The result of the last run(). */
static uint8_t out[ROOM + 8];
static uint8_t written;

static DiagnosticStatus run_room(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size,
                                 uint8_t capacity)
{
    calls[0] = 0;
    traced[0] = 0;
    memset(out, 0xee, sizeof out);
    written = 0xee;
    DiagnosticStatus status = inject(group, op, data, size, out, capacity, &written);
    /* Nothing is written past the room given. */
    for (unsigned i = capacity; i < sizeof out; ++i)
        assert(out[i] == 0xee);
    assert(written <= capacity);
    return status;
}

static DiagnosticStatus run(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size)
{
    return run_room(group, op, data, size, ROOM);
}

#define RUN(group, op, ...)                                                                        \
    run(group, op, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

/* The status, nothing written, and these calls. */
static void expect(DiagnosticStatus status, DiagnosticStatus expected, const char *what)
{
    assert(status == expected);
    assert(!strcmp(calls, what));
}

static void expect_queue_empty(void)
{
    Change change;
    assert(!change_queue_take(&change));
}

static void expect_change(ChangeOp operation, uint8_t source, uint8_t value)
{
    Change change;
    assert(change_queue_take(&change));
    assert(change.operation == operation && change.source == source && change.value == value);
}

/* Some bytes for an operation that reads none, or reads them past its
 * checks. */
static const uint8_t junk[ROOM] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

static bool known_group(unsigned group)
{
    switch (group) {
        case PATCH:
        case STICK:
        case CALIBRATION:
        case MAPPING:
        case HAPTICS:
        case EVENT:
        case STATUS:
        case POWER:
        case PAIRING:
        case MODE:
            return true;
        default:
            return false;
    }
}

static void check_groups(void)
{
    change_queue_init();
    for (unsigned group = 0; group < 256; ++group) {
        if (known_group(group))
            continue;
        for (unsigned op = 0; op < 256; op += 51) {
            expect(run(group, op, junk, sizeof junk), DIAGNOSTIC_UNKNOWN, "");
            assert(written == 0);
        }
    }
    expect_queue_empty();
    puts("Injection groups passed");
}

/* The operations each group knows; the rest answer DIAGNOSTIC_UNKNOWN. The
 * event group checks the size before it looks at the operation. */
static void check_unknown_operations(void)
{
    static const struct {
        uint8_t group, last;
    } groups[] = {{PATCH, 5},   {STICK, 3}, {CALIBRATION, 2}, {MAPPING, 3}, {HAPTICS, 2},
                  {STATUS, 13}, {POWER, 2}, {PAIRING, 3},     {MODE, 2}};
    change_queue_init();
    for (unsigned i = 0; i < sizeof groups / sizeof *groups; ++i)
        for (unsigned op = 0; op < 256; ++op) {
            if (op >= 1 && op <= groups[i].last)
                continue;
            expect(run(groups[i].group, op, junk, sizeof junk), DIAGNOSTIC_UNKNOWN, "");
            expect(run(groups[i].group, op, NULL, 0), DIAGNOSTIC_UNKNOWN, "");
            assert(written == 0);
        }

    static const bool event_known[18] = {[1] = 1,  [5] = 1,  [6] = 1,  [7] = 1,
                                         [8] = 1,  [11] = 1, [12] = 1, [13] = 1,
                                         [14] = 1, [15] = 1, [16] = 1, [17] = 1};
    for (unsigned op = 0; op < 256; ++op) {
        if (op == 0x80 || op == 0x81 || (op < 18 && event_known[op]))
            continue;
        const uint8_t zero[2] = {0, 0};
        expect(run(EVENT, op, zero, 2), DIAGNOSTIC_UNKNOWN, "");
        expect(run(EVENT, op, zero, 1), DIAGNOSTIC_INVALID, "");
        expect(run(EVENT, op, NULL, 0), DIAGNOSTIC_INVALID, "");
    }
    expect_queue_empty();
    puts("Unknown injections passed");
}

static void check_patch(void)
{
    change_queue_init();

    /* A slot request takes who asks and the slot, unchecked. */
    expect(run(PATCH, 1, junk, 1), DIAGNOSTIC_INVALID, "");
    expect(RUN(PATCH, 1, 9, 200, 7), DIAGNOSTIC_OK, "");
    expect_change(SELECT_SLOT, 9, 200);

    expect(run(PATCH, 2, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(PATCH, 2, 0x42, 1), DIAGNOSTIC_OK, "");
    expect_change(RESET_SETTINGS, 0, 0x42);

    expect(run(PATCH, 3, NULL, 0), DIAGNOSTIC_OK, "save_calibration;");

    /* A mode has to be one there is. */
    expect(run(PATCH, 4, NULL, 0), DIAGNOSTIC_INVALID, "");
    for (unsigned mode = 0; mode < 256; ++mode) {
        uint8_t data[] = {mode};
        bool valid = mode >= CONNECTION_DONGLE && mode <= CONNECTION_LAST;
        expect(run(PATCH, 4, data, 1), valid ? DIAGNOSTIC_OK : DIAGNOSTIC_INVALID, "");
        if (valid)
            expect_change(SET_MODE, 0, mode);
    }
    expect_queue_empty();
    assert(written == 0);
    puts("Patch injections passed");
}

static void expect_edit(LocalEditOp operation, uint8_t slot, uint8_t source, uint8_t target)
{
    Change change;
    assert(change_queue_take(&change) && change.operation == EDIT_MAPPING);
    assert(change.edit.operation == operation && change.edit.slot == slot &&
           change.edit.source == source && change.edit.target == target);
}

static void check_local_edit(void)
{
    change_queue_init();
    current.slot = 1;

    /* Five bytes, of which the last two are not read. */
    for (uint8_t size = 0; size < 5; ++size)
        expect(run(PATCH, 5, (const uint8_t[]){1, 0, 0, 0, 0}, size), DIAGNOSTIC_INVALID, "");
    expect(RUN(PATCH, 5, 0, 0, 0, 0, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(PATCH, 5, 5, 0, 0, 0, 0), DIAGNOSTIC_INVALID, "");
    expect_queue_empty();

    for (unsigned operation = LOCAL_EDIT_BUTTON; operation <= LOCAL_EDIT_STICK; ++operation)
        for (unsigned source = 0; source < 256; source += 3)
            for (unsigned target = 0; target < 256; target += 1) {
                uint8_t data[] = {operation, source, target, 0xaa, 0xbb};
                DiagnosticStatus status = run(PATCH, 5, data, sizeof data);
                if (operation == LOCAL_EDIT_GRIP) {
                    /* The grip level goes as it is, and no target with it. */
                    assert(status == DIAGNOSTIC_OK);
                    expect_edit(operation, 1, source, 0);
                    continue;
                }
                unsigned last = operation == LOCAL_EDIT_STICK ? 7 : 13;
                if (source > 21 || target > last) {
                    assert(status == DIAGNOSTIC_INVALID);
                    continue;
                }
                assert(status == DIAGNOSTIC_OK);
                expect_edit(operation, 1, source, target);
            }
    expect_queue_empty();

    /* The edit goes to the selected slot, which has to be one there is. */
    current.slot = 3;
    expect(RUN(PATCH, 5, LOCAL_EDIT_TURBO, 21, 13, 0, 0), DIAGNOSTIC_OK, "");
    expect_edit(LOCAL_EDIT_TURBO, 3, 21, 13);
    current.slot = 4;
    expect(RUN(PATCH, 5, LOCAL_EDIT_GRIP, 50, 0, 0, 0), DIAGNOSTIC_INVALID, "");
    expect_queue_empty();
    current.slot = 0;
    puts("Local edit injections passed");
}

static void check_stick(void)
{
    /* The battery: millivolts, little-endian, and whether to use them. */
    expect(RUN(STICK, 1, 0x34, 0x12), DIAGNOSTIC_INVALID, "");
    expect(RUN(STICK, 1, 0x34, 0x12, 0), DIAGNOSTIC_OK, "battery 4660 0;");
    expect(RUN(STICK, 1, 0xff, 0xff, 0x80, 9), DIAGNOSTIC_OK, "battery 65535 1;");

    /* The controls: flags, then whatever follows, handed on as it is. */
    expect(run(STICK, 2, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(STICK, 2, 0x81), DIAGNOSTIC_OK, "controls 81 size 0;");
    expect(RUN(STICK, 2, 0x03, 0x10, 0x20), DIAGNOSTIC_OK, "controls 03 size 2;10;20;");
    expect(run(STICK, 2, junk, sizeof junk), DIAGNOSTIC_OK,
           "controls 01 size 23;02;03;04;05;06;07;08;09;0a;0b;0c;00;00;00;00;00;00;00;00;00;00;00;"
           "00;");

    expect(run(STICK, 3, NULL, 0), DIAGNOSTIC_OK, "clear_overrides;");
    assert(written == 0);

    expect(run(CALIBRATION, 1, NULL, 0), DIAGNOSTIC_OK, "calibration;");
    expect(run(CALIBRATION, 2, junk, 4), DIAGNOSTIC_OK, "calibration_end;");
    assert(written == 0);
    puts("Stick and calibration injections passed");
}

static void check_mapping_group(void)
{
    /* Nothing to load again before a mapping is cached. */
    cache_ready = false;
    expect(run(MAPPING, 1, NULL, 0), DIAGNOSTIC_NOT_READY, "");
    assert(written == 0 && !strcmp(traced, "mbx Mp RldFail noRAM"));

    /* The slot and the little-endian size, if there is room for them. */
    cache_ready = true;
    expect(run(MAPPING, 1, NULL, 0), DIAGNOSTIC_OK, "mapping_enqueue 2 1 4660;");
    assert(written == 3 && out[0] == 2 && out[1] == 0x34 && out[2] == 0x12);
    assert(!strcmp(traced, "mbx Mp RldPost sl2 n4660"));
    assert(run_room(MAPPING, 1, NULL, 0, 2) == DIAGNOSTIC_OK && written == 0);
    assert(!strcmp(calls, "mapping_enqueue 2 1 4660;"));
    cache_ready = false;

    /* The version, and as much of the build as fits, without its end. */
    expect(run(MAPPING, 2, NULL, 0), DIAGNOSTIC_OK, "");
    assert(written == 5 && out[0] == 3 && out[1] == 9 && !memcmp(out + 2, "abc", 3));
    assert(!strcmp(traced, "mbx Mp LibVer 3.9"));
    for (uint8_t room = 0; room < 6; ++room) {
        assert(run_room(MAPPING, 2, NULL, 0, room) == DIAGNOSTIC_OK);
        if (room < 2) {
            assert(written == 0);
            continue;
        }
        unsigned fits = room - 2 < 3 ? room - 2 : 3;
        assert(written == 2 + fits && out[0] == 3 && out[1] == 9 && !memcmp(out + 2, "abc", fits));
    }
    build = "";
    assert(run(MAPPING, 2, NULL, 0) == DIAGNOSTIC_OK && written == 2);
    build = "abc";
    puts("Mapping injections passed");
}

static void check_keyboard(void)
{
    const uint8_t state[] = {0xff, 0x11, 0x21, 0x22, 0x23, 0x31,
                             0x80, 0x7f, 0x41, 0x51, 0x52, 0xfe};

    /* The wheel can be left out; anything shorter is turned down. */
    for (uint8_t size = 0; size < 11; ++size)
        expect(run(MAPPING, 3, state, size), DIAGNOSTIC_INVALID, "");
    expect(run(MAPPING, 3, NULL, 0), DIAGNOSTIC_INVALID, "");

    /* Only the groups of the desktop are kept, and they are the answer. */
    expect(run(MAPPING, 3, state, 11), DIAGNOSTIC_OK,
           "keyboard 1e 11 212223 31 -128 127 0 41 5152;");
    assert(written == 1 && out[0] == 0x1e);
    assert(!strcmp(traced, "mbx Mp ExtInj flags=1E"));
    expect(run(MAPPING, 3, state, 12), DIAGNOSTIC_OK,
           "keyboard 1e 11 212223 31 -128 127 -2 41 5152;");

    /* Without room the state still goes in. */
    assert(run_room(MAPPING, 3, (const uint8_t[]){0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 11, 0) ==
           DIAGNOSTIC_OK);
    assert(written == 0 && !strcmp(calls, "keyboard 00 00 000000 00 0 0 0 00 0000;"));
    puts("Keyboard injections passed");
}

static void check_haptics(void)
{
    expect(run(HAPTICS, 1, NULL, 0), DIAGNOSTIC_INVALID, "");
    for (unsigned group = 0; group < 256; ++group) {
        uint8_t data[] = {group};
        bool valid = group == 1 || group == 2 || group == 3 || group == 255;
        char what[32] = "";
        if (valid)
            snprintf(what, sizeof what, "haptics_reload %u;", group);
        expect(run(HAPTICS, 1, data, 1), valid ? DIAGNOSTIC_OK : DIAGNOSTIC_INVALID, what);
    }

    /* A pulse: its type, the levels, the times in little-endian and the
     * count. Only a custom pulse and a cancel are taken. */
    const uint8_t pulse[] = {0, 10, 20, 0x34, 0x12, 0x02, 0x01, 5};
    for (uint8_t size = 0; size < sizeof pulse; ++size)
        expect(run(HAPTICS, 2, pulse, size), DIAGNOSTIC_INVALID, "");
    expect(run(HAPTICS, 2, pulse, sizeof pulse), DIAGNOSTIC_OK, "pulse 0 10 20 4660 258 5;");
    expect(RUN(HAPTICS, 2, 1, 0, 0, 0, 0, 0, 0, 0, 9), DIAGNOSTIC_OK, "pulse 1 0 0 0 0 0;");
    for (unsigned type = 2; type < 256; ++type) {
        uint8_t data[sizeof pulse];
        memcpy(data, pulse, sizeof data);
        data[0] = type;
        expect(run(HAPTICS, 2, data, sizeof data), DIAGNOSTIC_INVALID, "");
    }
    assert(written == 0);
    puts("Haptic injections passed");
}

static void check_power(void)
{
    expect(run(POWER, 1, NULL, 0), DIAGNOSTIC_OK, "reboot;");
    assert(!strcmp(traced, "PWR reset inject"));
    expect(run(POWER, 2, NULL, 0), DIAGNOSTIC_INVALID, "");
    for (unsigned percent = 0; percent < 256; ++percent) {
        uint8_t data[] = {percent, 0xff};
        char what[32];
        snprintf(what, sizeof what, "percent %u;", percent > 10 ? 10 : percent);
        expect(run(POWER, 2, data, sizeof data), DIAGNOSTIC_OK, what);
    }
    assert(written == 0);
    puts("Power injections passed");
}

static void check_pairing(void)
{
    expect(run(PAIRING, 1, NULL, 0), DIAGNOSTIC_OK, "signal_pairing;");
    expect(run(PAIRING, 2, junk, 3), DIAGNOSTIC_OK, "signal_connected;");
    expect(run(PAIRING, 3, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(run(PAIRING, 3, junk, 1), DIAGNOSTIC_OK, "");

    change_queue_init();
    expect(run(MODE, 1, NULL, 0), DIAGNOSTIC_OK, "pairing_display;");
    expect(run(MODE, 2, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(MODE, 2, 0), DIAGNOSTIC_INVALID, "");
    for (unsigned transport = 0; transport < 256; ++transport)
        for (unsigned link = 0; link < 256; link += 1) {
            uint8_t data[] = {transport, link, 0xff};
            bool valid = transport <= TRANSPORT_INJECTED && link <= LINK_LAST;
            expect(run(MODE, 2, data, sizeof data), valid ? DIAGNOSTIC_OK : DIAGNOSTIC_INVALID, "");
            if (valid)
                expect_change(PAIR_RADIO, transport, link);
        }
    expect_queue_empty();
    assert(written == 0);
    puts("Pairing injections passed");
}

static void check_dry_run(void)
{
    expect(run(EVENT, 0x80, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(EVENT, 0x80, 7), DIAGNOSTIC_OK, "dry_run 1;");
    assert(written == 1 && out[0] == 1);
    expect(RUN(EVENT, 0x80, 0, 1), DIAGNOSTIC_OK, "dry_run 0;");
    assert(written == 1 && out[0] == 0);
    assert(run_room(EVENT, 0x80, (const uint8_t[]){1}, 1, 0) == DIAGNOSTIC_OK && written == 0);
    assert(!strcmp(calls, "dry_run 1;") && dry);
    dry = false;
    puts("Dry run injections passed");
}

static void check_radio_command(void)
{
    /* The command and the length of its payload, which has to be there. */
    expect(run(EVENT, 0x81, NULL, 0), DIAGNOSTIC_INVALID, "");
    expect(RUN(EVENT, 0x81, RADIO_CMD_SLOT), DIAGNOSTIC_INVALID, "");
    expect(RUN(EVENT, 0x81, RADIO_CMD_SLOT, 1), DIAGNOSTIC_INVALID, "");
    expect(RUN(EVENT, 0x81, RADIO_CMD_SLOT, 0), DIAGNOSTIC_OK, "output 32 size 0;");
    expect(RUN(EVENT, 0x81, RADIO_CMD_SLOT, 1, 3), DIAGNOSTIC_OK, "output 32 size 1;03;");
    /* What follows the payload is not handed on. */
    expect(RUN(EVENT, 0x81, RADIO_CMD_TRIGGER_TYPE, 2, 4, 5, 6), DIAGNOSTIC_OK,
           "output 35 size 2;04;05;");
    expect(RUN(EVENT, 0x81, 0xee, 1, 9), DIAGNOSTIC_OK, "output ee size 1;09;");

    /* The mode and the reset are taken only in a dry run. */
    dry = false;
    expect(RUN(EVENT, 0x81, RADIO_CMD_MODE, 1, 2), DIAGNOSTIC_INVALID, "");
    assert(!strcmp(traced, "mbx L RxReject c31 dry0"));
    expect(RUN(EVENT, 0x81, RADIO_CMD_RESET, 1, 2), DIAGNOSTIC_INVALID, "");
    assert(!strcmp(traced, "mbx L RxReject c3F dry0"));
    dry = true;
    expect(RUN(EVENT, 0x81, RADIO_CMD_MODE, 1, 2), DIAGNOSTIC_OK, "output 31 size 1;02;");
    expect(RUN(EVENT, 0x81, RADIO_CMD_RESET, 0), DIAGNOSTIC_OK, "output 3f size 0;");
    dry = false;
    assert(written == 0);
    puts("Radio command injections passed");
}

/* Operations 1 to 17 of the event group check a value and a detail byte and
 * do nothing else. */
static void check_events(void)
{
    for (unsigned op = 1; op <= 17; ++op) {
        unsigned last;
        switch (op) {
            case 5:
            case 11:
            case 17:
                last = 0;
                break;
            case 6:
            case 7:
            case 8:
            case 12:
            case 15:
            case 16:
                last = 1;
                break;
            case 13:
                last = 5;
                break;
            case 14:
                last = 4;
                break;
            case 1:
                last = 2;
                break;
            default:
                continue;
        }
        for (unsigned value = 0; value < 256; ++value)
            for (unsigned detail = 0; detail < 3; ++detail) {
                uint8_t data[] = {value, detail, 0xff};
                bool valid = value <= last && !detail && (op != 1 || value != 0);
                expect(run(EVENT, op, data, sizeof data),
                       valid ? DIAGNOSTIC_OK : DIAGNOSTIC_INVALID, "");
                assert(written == 0);
            }
        expect(run(EVENT, op, (const uint8_t[]){0}, 1), DIAGNOSTIC_INVALID, "");
    }
    puts("Event injections passed");
}

static void check_status(void)
{
    static const char *const expected[] = {
        [1] = "extra 2;scan;",      [2] = "extra 4;pairing;", [3] = "extra 0;disconnected;",
        [4] = "extra 1;connected;", [5] = "link_ready;",      [6] = "extra 1;link;",
        [7] = "extra 4;refresh;",   [8] = "clear;",           [9] = "override 0;",
        [10] = "override 1;",       [11] = "override 2;",     [12] = "override 4;",
        [13] = "override 5;",
    };
    for (unsigned op = 1; op <= 13; ++op) {
        expect(run(STATUS, op, NULL, 0), DIAGNOSTIC_OK, expected[op]);
        expect(run(STATUS, op, junk, sizeof junk), DIAGNOSTIC_OK, expected[op]);
        assert(written == 0);
    }
    puts("Status injections passed");
}

int main(void)
{
    check_groups();
    check_unknown_operations();
    check_patch();
    check_local_edit();
    check_stick();
    check_mapping_group();
    check_keyboard();
    check_haptics();
    check_power();
    check_pairing();
    check_dry_run();
    check_radio_command();
    check_events();
    check_status();
    return 0;
}
