/* The factory default mapping and the edits a local gesture makes to it, run
 * through the real mapping engine built for the build machine. */
#include "base/buttons.h"
#include "mapping/engine.h"
#include "mapping/format.h"
#include "mapping/mapping.h"
#include "mapping/xmul.h"
#include "profile/cache.h"
#include "profile/defaults.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The cache file also holds the record checks; its flash calls find
 * nothing and store nothing. */
uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    (void)index, (void)out, (void)capacity;
    return 0;
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    (void)index, (void)data, (void)size;
    return true;
}

/* A gesture names its target by the bit it sets in the report, in this
 * order, and its source by a key number: the extra buttons are 14 to 21. */
static const uint8_t standard[14] = {
    GP_A,     GP_B,   GP_X,   GP_Y,       GP_LB,        GP_RB,        GP_SELECT,
    GP_START, GP_THL, GP_THR, GP_DPAD_UP, GP_DPAD_DOWN, GP_DPAD_LEFT, GP_DPAD_RIGHT,
};
static const uint8_t extra[8] = {GP_C, GP_Z, GP_M1, GP_M2, GP_M3, GP_M4, GP_M5, GP_M6};
enum { FIRST_EXTRA = 14 };

static Inputs inputs;
static uint8_t record[MAPPING_CAPACITY];
static unsigned payload;

static void step(unsigned ms)
{
    for (unsigned i = 0; i < ms; ++i) {
        inputs.controls.buttons_valid = 1;
        inputs.controls.axes_valid = 1;
        mapping_update(1, &inputs);
    }
}

static uint16_t press(uint32_t mask)
{
    inputs.controls.buttons.mask = mask;
    step(3);
    return inputs.controls.mapped.buttons;
}

static void activate(void)
{
    seal_mapping(record, payload);
    assert(check_mapping(record, payload + MAPPING_HEADER) == MAP_OK);
    mapping_enqueue(0, record, payload + MAPPING_HEADER);
    press(0);
}

static void load_default(void)
{
    uint16_t size = 0;
    const uint8_t *factory = default_mapping(&size);
    assert(validate_mapping(factory, size) == MAP_OK);
    memcpy(record, factory, size);
    payload = size - MAPPING_HEADER;
    activate();
}

#define BIT(n) (1u << (n))

static void check_default(void)
{
    load_default();
    assert(inputs.controls.mapped.valid && press(0) == 0);

    /* Every standard button reports as itself and nothing else. */
    for (unsigned i = 0; i < 14; ++i)
        assert(press(BIT(standard[i])) == BIT(i));
    assert(press(BIT(GP_A) | BIT(GP_RB) | BIT(GP_DPAD_LEFT)) == (BIT(0) | BIT(5) | BIT(12)));

    /* An extra button does nothing until it is bound. */
    for (unsigned i = 0; i < 8; ++i)
        assert(press(BIT(extra[i])) == 0);
    press(0);

    /* The triggers pass through unchanged. */
    for (unsigned value = 0; value <= 255; ++value) {
        inputs.controls.lt = value;
        inputs.controls.rt = 255 - value;
        step(1);
        assert(inputs.controls.mapped.lt == value && inputs.controls.mapped.rt == 255 - value);
    }
    inputs.controls.lt = inputs.controls.rt = 0;

    /* A stick at rest reads zero, the end of travel stays the end of travel,
     * and pushing further never reads as less. */
    for (unsigned axis = 0; axis < 4; ++axis) {
        int previous = INT16_MIN;
        for (int value = INT16_MIN; value <= INT16_MAX; value += 257) {
            memset(inputs.controls.sticks, 0, sizeof inputs.controls.sticks);
            inputs.controls.sticks[axis] = value;
            step(1);
            int out = inputs.controls.mapped.sticks[axis];
            assert(out >= previous);
            assert((value < 0 && out <= 0) || (value > 0 && out >= 0) || (!value && !out));
            previous = out;
        }
        assert(previous == INT16_MAX);
        /* The far negative end is the one input that comes out short of full
         * scale: -32768 gives -32760 where -32767 gives -32767. */
        inputs.controls.sticks[axis] = INT16_MIN;
        step(1);
        assert(inputs.controls.mapped.sticks[axis] <= -INT16_MAX + 16);
    }
    memset(inputs.controls.sticks, 0, sizeof inputs.controls.sticks);
    step(1);
}

static void check_bindings(void)
{
    /* Any extra button can be bound to any standard one: then it reports
     * that button, the others stay unbound, and the standard buttons work. */
    for (unsigned source = 0; source < 8; ++source) {
        for (unsigned target = 0; target < 14; ++target) {
            load_default();
            assert(!xmul_set_button(record + MAPPING_HEADER, &payload, MAPPING_PAYLOAD,
                                    FIRST_EXTRA + source, target, 0));
            activate();
            for (unsigned i = 0; i < 8; ++i)
                assert(press(BIT(extra[i])) == (i == source ? BIT(target) : 0));
            assert(press(0) == 0);
            assert(press(BIT(standard[3])) == BIT(3));

            Binding kind = BINDING_NONE;
            uint8_t reported = UINT8_MAX;
            assert(!xmul_binding(record + MAPPING_HEADER, payload, FIRST_EXTRA + source, &kind,
                                 &reported));
            assert(kind == BINDING_BUTTON && reported == target);
        }
    }

    /* Several bindings live side by side, and binding a button again
     * replaces what it had. */
    load_default();
    uint8_t *data = record + MAPPING_HEADER;
    assert(!xmul_set_button(data, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 2, 0, 0));
    assert(!xmul_set_button(data, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 3, 1, 0));
    assert(!xmul_set_button(data, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 2, 7, 0));
    activate();
    assert(press(BIT(GP_M1)) == BIT(7) && press(BIT(GP_M2)) == BIT(1));
    assert(press(BIT(GP_M1) | BIT(GP_M2)) == (BIT(7) | BIT(1)));
    press(0);
}

static void check_turbo(void)
{
    /* A turbo binding presses and releases its button over and over while
     * the source is held, and stops with it. */
    load_default();
    uint8_t *data = record + MAPPING_HEADER;
    assert(!xmul_set_turbo(data, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 2, 0));
    activate();
    Binding kind = BINDING_NONE;
    assert(!xmul_binding(data, payload, FIRST_EXTRA + 2, &kind, NULL) && kind == BINDING_TURBO);

    inputs.controls.buttons.mask = BIT(GP_M1);
    unsigned presses = 0, pressed_ms = 0, longest = 0, run = 0, previous = 0;
    for (unsigned ms = 0; ms < 1000; ++ms) {
        step(1);
        unsigned down = inputs.controls.mapped.buttons == BIT(0);
        assert(down || inputs.controls.mapped.buttons == 0);
        presses += down && !previous;
        pressed_ms += down;
        run = down == previous ? run + 1 : 1;
        if (run > longest)
            longest = run;
        previous = down;
    }
    assert(presses >= 5 && longest <= 200);
    assert(pressed_ms > 200 && pressed_ms < 800);
    press(0);
    for (unsigned ms = 0; ms < 300; ++ms) {
        step(1);
        assert(inputs.controls.mapped.buttons == 0);
    }

    /* Binding the same source plainly again ends the turbo. */
    assert(!xmul_set_button(data, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 2, 0, 0));
    activate();
    inputs.controls.buttons.mask = BIT(GP_M1);
    step(5);
    for (unsigned ms = 0; ms < 300; ++ms) {
        step(1);
        assert(inputs.controls.mapped.buttons == BIT(0));
    }
    press(0);
}

static void check_stick_bindings(void)
{
    /* A button bound to a stick direction pushes one axis all the way one
     * way; the eight directions are the two ways of the four axes. */
    unsigned seen = 0;
    for (unsigned direction = 0; direction < 8; ++direction) {
        load_default();
        assert(!xmul_set_stick(record + MAPPING_HEADER, &payload, MAPPING_PAYLOAD, FIRST_EXTRA + 2,
                               direction));
        activate();
        assert(press(BIT(GP_M1)) == 0);
        unsigned moved = 0;
        for (unsigned axis = 0; axis < 4; ++axis) {
            int value = inputs.controls.mapped.sticks[axis];
            if (!value)
                continue;
            assert(abs(value) > 32000);
            seen |= BIT(2 * axis + (value > 0));
            ++moved;
        }
        assert(moved == 1);
        press(0);
        for (unsigned axis = 0; axis < 4; ++axis)
            assert(inputs.controls.mapped.sticks[axis] == 0);
    }
    assert(seen == 0xff);
}

static void check_damage(void)
{
    /* The record check notices any one flipped bit. */
    uint16_t size = 0;
    const uint8_t *factory = default_mapping(&size);
    uint8_t *copy = malloc(size);
    memcpy(copy, factory, size);
    for (unsigned i = 0; i < size; ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            copy[i] ^= BIT(bit);
            assert(check_mapping(copy, size) != MAP_OK);
            copy[i] ^= BIT(bit);
        }
    }

    /* Whatever a payload holds, loading it and running frames with it reads
     * and writes nothing outside it: the sanitizers stop the test otherwise.
     * Payloads are cut short at every length and have every byte replaced by
     * several values, in exactly sized blocks. */
    unsigned length = size - MAPPING_HEADER;
    for (unsigned cut = 0; cut <= length; ++cut) {
        uint8_t *block = malloc(cut ? cut : 1);
        memcpy(block, factory + MAPPING_HEADER, cut);
        if (!engine_load(block, cut)) {
            press(UINT32_MAX);
            press(0);
        }
        free(block);
    }
    static const uint8_t values[] = {0, 1, 2, 7, 33, 34, 35, 127, 128, 254, 255};
    uint8_t *block = malloc(length);
    for (unsigned i = 0; i < length; ++i) {
        for (unsigned v = 0; v < sizeof values; ++v) {
            memcpy(block, factory + MAPPING_HEADER, length);
            block[i] = values[v];
            if (!engine_load(block, length)) {
                inputs.controls.lt = inputs.controls.rt = 200;
                inputs.controls.sticks[0] = inputs.controls.sticks[3] = 30000;
                press(UINT32_MAX);
                inputs.controls.lt = inputs.controls.rt = 0;
                memset(inputs.controls.sticks, 0, sizeof inputs.controls.sticks);
                press(0);
            }
        }
    }
    free(block);
    free(copy);
}

int main(void)
{
    mapping_init();
    check_default();
    check_bindings();
    check_turbo();
    check_stick_bindings();
    check_damage();
    puts("Default mapping, button, turbo and stick bindings and damaged records passed");
    return 0;
}
