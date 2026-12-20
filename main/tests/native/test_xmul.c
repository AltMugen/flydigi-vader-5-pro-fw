/* Reading and editing a stored profile. The blobs are put together here,
 * byte by byte, from the layout in mapping/format.h. Damaged ones sit in
 * heap blocks of their exact size, so the sanitizers stop the test on any
 * access outside them. */
#include "base/util.h"
#include "mapping/action.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include "mapping/validate.h"
#include "mapping/xmul.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The profile cache is linked but not used. */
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

enum { FIRST_VERSION = 5, LAST_VERSION = 10, GUARD = 0x5a };

typedef struct {
    uint8_t bytes[8192];
    unsigned size, version;
} Blob;

static void put(Blob *blob, const uint8_t *bytes, unsigned size)
{
    assert(blob->size + size <= sizeof blob->bytes);
    memcpy(blob->bytes + blob->size, bytes, size);
    blob->size += size;
}

#define PUT(blob, ...)                                                                             \
    do {                                                                                           \
        const uint8_t bytes_[] = {__VA_ARGS__};                                                    \
        put((blob), bytes_, sizeof bytes_);                                                        \
    } while (0)

static void begin(Blob *blob, unsigned version, unsigned layers)
{
    memset(blob, 0, sizeof *blob);
    blob->version = version;
    PUT(blob, 'X', 'M', 'U', 'L', version, 0, 0, 0);
    PUT(blob, 1, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25);
    PUT(blob, layers, 31, 32, 33);
}

static void layer(Blob *blob, unsigned id, unsigned activators, unsigned macros)
{
    PUT(blob, id, 0, activators, activators >> 8, macros, macros >> 8, 41, 42);
}

static void activator(Blob *blob, unsigned source, unsigned bindings)
{
    PUT(blob, source, bindings, 51, 52);
}

/* Version 8 gave an action its fourth byte. */
static void action(Blob *blob, unsigned type, unsigned a, unsigned b)
{
    PUT(blob, type, a, b);
    if (blob->version >= 8)
        PUT(blob, 0);
}

static void binding(Blob *blob, unsigned when, unsigned type, unsigned a, unsigned b)
{
    PUT(blob, when);
    action(blob, type, a, b);
}

enum { EXTRA_MACROS = 2 };

/* Two macros, then from version 7 zones on one trigger and one stick. */
static void extras(Blob *blob)
{
    PUT(blob, 1, 0, 10, 0, 2, 0);
    for (unsigned i = 0; i < 2; ++i) {
        PUT(blob, 1 - i);
        action(blob, ACTION_KEY, 4 + i, 1);
        PUT(blob, 10 * i, 0);
    }
    PUT(blob, 2, 0, 10, 0, 0, 0);
    if (blob->version < 7)
        return;
    PUT(blob, 0, 1, 2);
    for (unsigned i = 0; i < 2; ++i) {
        PUT(blob, 100 * i, 100 * i + 50);
        action(blob, ACTION_BUTTON, i, 0);
    }
    PUT(blob, 1, 0, 8);
    for (unsigned i = 0; i < 8; ++i) {
        PUT(blob, 10, 200, i);
        action(blob, ACTION_KEY, 20 + i, 0);
    }
    PUT(blob, 0);
}

static void second_layer(Blob *blob)
{
    layer(blob, 1, 1, EXTRA_MACROS);
    activator(blob, PAD_M1, 1);
    binding(blob, 0, ACTION_TURBO, PAD_START, 9);
    extras(blob);
}

static void other_curves(Blob *blob)
{
    PUT(blob, CURVE_LEFT_STICK, 12, 0, 0, 255, 255, 1, 80, 90, 0, 0, 0, 0, 4);
    PUT(blob, 77, 1, 78); /* a tag nobody knows */
}

static void end_curves(Blob *blob)
{
    PUT(blob, 255, 0);
}

/* The first `size` bytes in a heap block of exactly `room` bytes. */
static uint8_t *boxed(const Blob *blob, unsigned size, unsigned room)
{
    assert(size <= room);
    uint8_t *block = malloc(room ? room : 1);
    assert(block);
    memset(block, GUARD, room);
    memcpy(block, blob->bytes, size);
    return block;
}

static void expect_binding(const uint8_t *data, unsigned size, unsigned source, Binding kind,
                           unsigned target)
{
    Binding found = 99;
    uint8_t reported = 99;
    assert(xmul_binding(data, size, source, &found, &reported) == XMUL_OK);
    assert(found == kind && reported == target);
    found = 99;
    assert(xmul_binding(data, size, source, &found, NULL) == XMUL_OK && found == kind);
}

static void expect_read(const Blob *blob, unsigned source, Binding kind, unsigned target)
{
    uint8_t *block = boxed(blob, blob->size, blob->size);
    expect_binding(block, blob->size, source, kind, target);
    free(block);
}

static const struct {
    uint8_t type, a, b;
    uint8_t kind, target;
} single_bindings[] = {
    {ACTION_BUTTON, PAD_A, 0, BINDING_BUTTON, PAD_A},
    {ACTION_BUTTON, PAD_DPAD_RIGHT, 0, BINDING_BUTTON, PAD_DPAD_RIGHT},
    /* An output button is one of the standard ones. */
    {ACTION_BUTTON, PAD_C, 0, BINDING_BUTTON, UINT8_MAX},
    {ACTION_TURBO, PAD_B, 5, BINDING_TURBO, PAD_B},
    {ACTION_TURBO, PAD_C, 5, BINDING_TURBO, UINT8_MAX},
    /* Up, down, left and right on the left stick, then on the right. The
     * sign of the deflection decides and not its size. */
    {ACTION_LEFT_STICK, 0, 127, BINDING_STICK, 0},
    {ACTION_LEFT_STICK, 0, 1, BINDING_STICK, 0},
    {ACTION_LEFT_STICK, 0, 0x81, BINDING_STICK, 1},
    {ACTION_LEFT_STICK, 0, 0x80, BINDING_STICK, 1},
    {ACTION_LEFT_STICK, 0xff, 0, BINDING_STICK, 2},
    {ACTION_LEFT_STICK, 64, 0, BINDING_STICK, 3},
    {ACTION_RIGHT_STICK, 0, 127, BINDING_STICK, 4},
    {ACTION_RIGHT_STICK, 0, 0x81, BINDING_STICK, 5},
    {ACTION_RIGHT_STICK, 0x81, 0, BINDING_STICK, 6},
    {ACTION_RIGHT_STICK, 127, 0, BINDING_STICK, 7},
    /* A diagonal and no deflection at all are no direction. */
    {ACTION_LEFT_STICK, 0, 0, BINDING_OTHER, UINT8_MAX},
    {ACTION_LEFT_STICK, 127, 127, BINDING_OTHER, UINT8_MAX},
    {ACTION_RIGHT_STICK, 0x81, 127, BINDING_OTHER, UINT8_MAX},
    {ACTION_KEY, 4, 0, BINDING_OTHER, UINT8_MAX},
    {ACTION_MOVE, 0, 127, BINDING_OTHER, UINT8_MAX},
    {ACTION_LEFT_TRIGGER, 1, 0, BINDING_OTHER, UINT8_MAX},
};

/* One activator with the classes of action that `classes` has a bit for, the
 * weakest first or last. */
static void check_precedence(unsigned version, unsigned classes, bool weakest_last)
{
    static const uint8_t actions[4][3] = {
        {ACTION_KEY, 4, 0},
        {ACTION_LEFT_STICK, 127, 0},
        {ACTION_BUTTON, PAD_X, 0},
        {ACTION_TURBO, PAD_Y, 5},
    };
    static Blob blob;
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i)
        count += classes >> i & 1;
    begin(&blob, version, 1);
    layer(&blob, 0, 1, 0);
    activator(&blob, PAD_M2, count);
    for (unsigned n = 0; n < 4; ++n) {
        unsigned i = weakest_last ? 3 - n : n;
        if (classes >> i & 1)
            binding(&blob, n, actions[i][0], actions[i][1], actions[i][2]);
    }
    if (classes & 8)
        expect_read(&blob, PAD_M2, BINDING_TURBO, PAD_Y);
    else if (classes & 4)
        expect_read(&blob, PAD_M2, BINDING_BUTTON, PAD_X);
    else if (classes & 2)
        expect_read(&blob, PAD_M2, BINDING_STICK, 3);
    else
        expect_read(&blob, PAD_M2, classes ? BINDING_OTHER : BINDING_NONE, UINT8_MAX);
}

static void check_reading(void)
{
    static Blob blob;
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version) {
        for (unsigned i = 0; i < ARRAY_SIZE(single_bindings); ++i) {
            /* What other sources are bound to does not count. */
            unsigned source = i % KEY_COUNT;
            begin(&blob, version, 1);
            layer(&blob, 0, 3, 0);
            activator(&blob, (source + 1) % KEY_COUNT, 2);
            binding(&blob, 0, ACTION_TURBO, PAD_LS, 5);
            binding(&blob, 0, ACTION_BUTTON, PAD_RS, 0);
            activator(&blob, source, 1);
            binding(&blob, 0, single_bindings[i].type, single_bindings[i].a, single_bindings[i].b);
            activator(&blob, (source + 2) % KEY_COUNT, 1);
            binding(&blob, 0, ACTION_BUTTON, PAD_LB, 0);
            expect_read(&blob, source, single_bindings[i].kind, single_bindings[i].target);
            expect_read(&blob, (source + 2) % KEY_COUNT, BINDING_BUTTON, PAD_LB);
            expect_read(&blob, (source + 3) % KEY_COUNT, BINDING_NONE, UINT8_MAX);
        }

        /* Turbo goes before a button, a button before a stick, a stick
         * before the rest, in whatever order they come. */
        for (unsigned classes = 0; classes < 16; ++classes) {
            check_precedence(version, classes, false);
            check_precedence(version, classes, true);
        }

        /* Of several in one class the last valid target is reported. */
        begin(&blob, version, 1);
        layer(&blob, 0, 2, 0);
        activator(&blob, PAD_M2, 2);
        binding(&blob, 0, ACTION_BUTTON, PAD_A, 0);
        binding(&blob, 0, ACTION_BUTTON, PAD_B, 0);
        activator(&blob, PAD_M2, 2);
        binding(&blob, 0, ACTION_BUTTON, PAD_X, 0);
        binding(&blob, 0, ACTION_BUTTON, PAD_LT, 0);
        expect_read(&blob, PAD_M2, BINDING_BUTTON, PAD_X);

        /* Only the first layer is read, and a mapping without layers binds
         * nothing. */
        begin(&blob, version, 2);
        layer(&blob, 0, 0, EXTRA_MACROS);
        extras(&blob);
        second_layer(&blob);
        expect_read(&blob, PAD_M1, BINDING_NONE, UINT8_MAX);
        begin(&blob, version, 0);
        expect_read(&blob, PAD_M1, BINDING_NONE, UINT8_MAX);
    }
    puts("Bindings of every class, their precedence and their targets passed");
}

static void refuse_read(const uint8_t *data, unsigned size, XmulError error)
{
    Binding found = 99;
    uint8_t reported = 99;
    assert(xmul_binding(data, size, PAD_M1, &found, &reported) == error);
    assert(found == BINDING_NONE && reported == UINT8_MAX);
}

static void check_read_arguments(void)
{
    static Blob blob;
    Binding found;
    uint8_t target;
    begin(&blob, 10, 1);
    layer(&blob, 0, 0, 0);
    assert(xmul_binding(NULL, blob.size, PAD_A, &found, &target) == XMUL_BAD_ARGUMENT);
    assert(xmul_binding(blob.bytes, blob.size, PAD_A, NULL, &target) == XMUL_BAD_ARGUMENT);
    for (unsigned source = 0; source <= UINT8_MAX; ++source)
        assert(xmul_binding(blob.bytes, blob.size, source, &found, &target) ==
               (source < KEY_COUNT ? XMUL_OK : XMUL_BAD_ARGUMENT));

    for (unsigned version = 0; version <= UINT8_MAX; ++version) {
        blob.bytes[4] = version;
        if (version < FIRST_VERSION || version > LAST_VERSION)
            refuse_read(blob.bytes, blob.size, XMUL_UNSUPPORTED);
        else
            expect_binding(blob.bytes, blob.size, PAD_A, BINDING_NONE, UINT8_MAX);
    }
    blob.bytes[4] = 10;
    for (unsigned i = 0; i < 4; ++i) {
        blob.bytes[i] ^= 1;
        refuse_read(blob.bytes, blob.size, XMUL_BAD_HEADER);
        blob.bytes[i] ^= 1;
    }
}

static void check_read_truncation(unsigned version)
{
    /* What follows the first layer's activators does not matter to a
     * reader. */
    static Blob blob;
    begin(&blob, version, 1);
    layer(&blob, 0, 2, EXTRA_MACROS);
    activator(&blob, PAD_M2, 3);
    for (unsigned i = 0; i < 3; ++i)
        binding(&blob, 0, ACTION_KEY, i, 0);
    activator(&blob, PAD_M1, 2);
    binding(&blob, 0, ACTION_KEY, 1, 0);
    binding(&blob, 0, ACTION_BUTTON, PAD_LB, 0);
    unsigned needed = blob.size;
    extras(&blob);
    for (unsigned cut = 0; cut <= blob.size; ++cut) {
        uint8_t *block = boxed(&blob, cut, cut);
        if (cut < XMUL_LAYERS)
            refuse_read(block, cut, XMUL_BAD_HEADER);
        else if (cut < needed)
            refuse_read(block, cut, XMUL_TRUNCATED);
        else
            expect_binding(block, cut, PAD_M1, BINDING_BUTTON, PAD_LB);
        free(block);
    }

    /* Counts that promise more than the blob holds. */
    uint8_t *block = boxed(&blob, needed, needed);
    block[XMUL_LAYERS + 2] = 3;
    refuse_read(block, needed, XMUL_TRUNCATED);
    block[XMUL_LAYERS + 2] = block[XMUL_LAYERS + 3] = UINT8_MAX;
    refuse_read(block, needed, XMUL_TRUNCATED);
    block[XMUL_LAYERS + 2] = 2;
    block[XMUL_LAYERS + 3] = 0;
    expect_binding(block, needed, PAD_M1, BINDING_BUTTON, PAD_LB);
    unsigned stride = version >= 8 ? 5 : 4;
    for (unsigned count = 0; count <= UINT8_MAX; ++count) {
        block[XMUL_MAPPINGS + 1] = count;
        Binding kind = 99;
        XmulError error = xmul_binding(block, needed, PAD_M1, &kind, NULL);
        assert(error == XMUL_OK || error == XMUL_TRUNCATED);
        /* The second activator has no room left for its header. */
        if (XMUL_MAPPINGS + 2 * XMUL_ACTIVATOR + count * stride > needed)
            assert(error == XMUL_TRUNCATED && kind == BINDING_NONE);
    }
    free(block);
}

static void check_read_refusals(void)
{
    check_read_arguments();
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version)
        check_read_truncation(version);
    puts("Refusal to read damaged, truncated and unknown profiles passed");
}

typedef enum { SET_BUTTON, SET_TURBO, SET_STICK, SET_GRIP, EDITS } Edit;

enum { BUTTON_FLAGS = 3 };

static XmulError apply(Edit edit, uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                       uint8_t target)
{
    switch (edit) {
        case SET_BUTTON:
            return xmul_set_button(data, size, limit, source, target, BUTTON_FLAGS);
        case SET_TURBO:
            return xmul_set_turbo(data, size, limit, source, target);
        case SET_STICK:
            return xmul_set_stick(data, size, limit, source, target);
        default:
            return xmul_set_grip(data, size, limit, target);
    }
}

static void expect_read_back(Edit edit, const uint8_t *data, unsigned size, unsigned source,
                             unsigned target)
{
    static const Binding kinds[] = {BINDING_BUTTON, BINDING_TURBO, BINDING_STICK};
    if (edit != SET_GRIP)
        expect_binding(data, size, source, kinds[edit], target);
}

/* A refused edit leaves the profile and its size alone. The block ends at
 * the limit, or at the profile's end if that is further. */
static void refuse(Edit edit, const Blob *blob, unsigned size, unsigned limit, XmulError error)
{
    unsigned room = size > limit ? size : limit;
    uint8_t *block = boxed(blob, size, room);
    uint8_t *before = boxed(blob, size, room);
    unsigned after = size;
    assert(apply(edit, block, &after, limit, PAD_M1, 1) == error);
    assert(after == size && !memcmp(block, before, room));
    free(block);
    free(before);
}

/* The edit gives exactly the expected profile when the limit leaves no byte
 * to spare, and is refused with one byte less. */
static void expect_edit(Edit edit, const Blob *from, unsigned source, unsigned target,
                        const Blob *expected)
{
    unsigned room = from->size > expected->size ? from->size : expected->size;
    uint8_t *block = boxed(from, from->size, room);
    unsigned size = from->size;
    assert(apply(edit, block, &size, expected->size, source, target) == XMUL_OK);
    assert(size == expected->size && !memcmp(block, expected->bytes, size));
    expect_read_back(edit, block, size, source, target);

    /* The same edit again changes nothing. */
    assert(apply(edit, block, &size, expected->size, source, target) == XMUL_OK);
    assert(size == expected->size && !memcmp(block, expected->bytes, size));

    memcpy(block, from->bytes, from->size);
    size = from->size;
    assert(apply(edit, block, &size, expected->size - 1, source, target) == XMUL_NO_SPACE);
    assert(size == from->size && !memcmp(block, from->bytes, size));
    free(block);
}

/* Everything behind the activators of the first layer. */
static void rest_of_profile(Blob *blob)
{
    extras(blob);
    second_layer(blob);
    if (blob->version >= 6)
        other_curves(blob);
    end_curves(blob);
}

/* The one binding an edit makes: it acts while the key is held. */
static void new_activator(Blob *blob, Edit edit, unsigned source, unsigned target)
{
    static const uint8_t directions[8][3] = {
        {ACTION_LEFT_STICK, 0, 127},   {ACTION_LEFT_STICK, 0, 0x81}, {ACTION_LEFT_STICK, 0x81, 0},
        {ACTION_LEFT_STICK, 127, 0},   {ACTION_RIGHT_STICK, 0, 127}, {ACTION_RIGHT_STICK, 0, 0x81},
        {ACTION_RIGHT_STICK, 0x81, 0}, {ACTION_RIGHT_STICK, 127, 0},
    };
    PUT(blob, source, 1, 0, 0);
    if (edit == SET_BUTTON)
        binding(blob, 0, ACTION_BUTTON, target, BUTTON_FLAGS);
    else if (edit == SET_TURBO)
        binding(blob, 0, ACTION_TURBO, target, 5); /* tens of milliseconds */
    else
        binding(blob, 0, directions[target][0], directions[target][1], directions[target][2]);
}

static void check_replacement(unsigned version, Edit edit, unsigned target)
{
    /* M1 has two activators around those of M2 and A. Both go, the others
     * stay in order, and the new one comes last. */
    static Blob from, expected;
    begin(&from, version, 2);
    layer(&from, 0, 4, EXTRA_MACROS);
    activator(&from, PAD_M1, 2);
    binding(&from, 0, ACTION_KEY, 4, 0);
    binding(&from, 1, ACTION_BUTTON, PAD_LS, 0);
    activator(&from, PAD_M2, 1);
    binding(&from, 6, ACTION_BUTTON, PAD_RS, 0);
    activator(&from, PAD_M1, 0);
    activator(&from, PAD_A, 0);
    rest_of_profile(&from);

    begin(&expected, version, 2);
    layer(&expected, 0, 3, EXTRA_MACROS);
    activator(&expected, PAD_M2, 1);
    binding(&expected, 6, ACTION_BUTTON, PAD_RS, 0);
    activator(&expected, PAD_A, 0);
    new_activator(&expected, edit, PAD_M1, target);
    rest_of_profile(&expected);
    expect_edit(edit, &from, PAD_M1, target, &expected);
}

static void check_binding_edits(void)
{
    static Blob from, expected;
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version) {
        for (unsigned target = 0; target < GAMEPAD_KEYS; ++target) {
            check_replacement(version, SET_BUTTON, target);
            check_replacement(version, SET_TURBO, target);
        }
        for (unsigned direction = 0; direction < 8; ++direction)
            check_replacement(version, SET_STICK, direction);

        /* Every source can get its first binding, also in an empty layer. */
        for (unsigned source = 0; source < KEY_COUNT; ++source) {
            begin(&from, version, 1);
            layer(&from, 0, 0, 0);
            begin(&expected, version, 1);
            layer(&expected, 0, 1, 0);
            new_activator(&expected, SET_TURBO, source, PAD_B);
            if (version >= 7) {
                PUT(&from, 0, 0, 0, 0);
                PUT(&expected, 0, 0, 0, 0);
            }
            expect_edit(SET_TURBO, &from, source, PAD_B, &expected);
        }
    }
    puts("Button, turbo and stick edits in every version passed");
}

static void grip_record(Blob *blob, unsigned tag, unsigned level)
{
    /* Enabled, from (0, 0) to (255, level), without interior points. */
    PUT(blob, tag, 12, 1, 0, 0, 255, level, 0, 0, 0, 0, 0, 0, 0);
}

static void check_grip(unsigned version, unsigned layers, unsigned level)
{
    static Blob from, expected;
    begin(&expected, version, layers);
    if (layers) {
        layer(&expected, 0, 1, EXTRA_MACROS);
        activator(&expected, PAD_M2, 1);
        binding(&expected, 0, ACTION_BUTTON, PAD_A, 0);
        extras(&expected);
    }
    if (layers > 1)
        second_layer(&expected);
    unsigned curves = expected.size;
    other_curves(&expected);
    unsigned kept = expected.size;
    grip_record(&expected, CURVE_GRIP_LEFT, level);
    grip_record(&expected, CURVE_GRIP_RIGHT, level);
    end_curves(&expected);

    /* The old pair goes wherever it stands, and so does whatever comes after
     * the terminator. */
    from = expected;
    from.size = curves;
    PUT(&from, CURVE_GRIP_RIGHT, 1, 2);
    other_curves(&from);
    PUT(&from, CURVE_GRIP_LEFT, 3, 4, 5, 6);
    end_curves(&from);
    expect_edit(SET_GRIP, &from, PAD_A, level, &expected);
    PUT(&from, 1, 2, 3, 4, 5);
    expect_edit(SET_GRIP, &from, PAD_A, level, &expected);

    /* A missing terminator is added, and the beginning of a record that the
     * profile cuts short is dropped. */
    from = expected;
    from.size = kept;
    expect_edit(SET_GRIP, &from, PAD_A, level, &expected);
    PUT(&from, CURVE_LT);
    expect_edit(SET_GRIP, &from, PAD_A, level, &expected);
    PUT(&from, 11, 0, 0, 255, 255, 0, 0, 0, 0, 0, 0);
    expect_edit(SET_GRIP, &from, PAD_A, level, &expected);
}

static void check_grip_edits(void)
{
    static const uint8_t levels[] = {0, 1, 128, 255};
    for (unsigned version = 6; version <= LAST_VERSION; ++version)
        for (unsigned layers = 0; layers <= 2; ++layers)
            for (unsigned i = 0; i < ARRAY_SIZE(levels); ++i)
                check_grip(version, layers, levels[i]);
    puts("Grip motor edits and the curves they keep passed");
}

static XmulError unless_old(Edit edit, unsigned version, XmulError error)
{
    /* Version 5 has no curves to edit. */
    return edit == SET_GRIP && version < 6 ? XMUL_UNSUPPORTED : error;
}

static void check_edit_truncation(Blob *blob, unsigned version)
{
    begin(blob, version, 2);
    layer(blob, 0, 2, EXTRA_MACROS);
    activator(blob, PAD_M1, 1);
    binding(blob, 0, ACTION_KEY, 4, 0);
    activator(blob, PAD_M2, 2);
    binding(blob, 0, ACTION_KEY, 4, 0);
    binding(blob, 0, ACTION_KEY, 5, 0);
    extras(blob);
    unsigned first_layer = blob->size;
    second_layer(blob);
    unsigned layers = blob->size;
    end_curves(blob);

    /* An edit of a binding needs the first layer whole, an edit of a curve
     * needs all of them. */
    for (unsigned cut = 0; cut <= blob->size; ++cut) {
        for (unsigned edit = 0; edit < EDITS; ++edit) {
            XmulError error = XMUL_OK;
            if (cut < XMUL_LAYERS)
                error = XMUL_BAD_HEADER;
            else if (cut < (edit == SET_GRIP ? layers : first_layer))
                error = unless_old(edit, version, XMUL_TRUNCATED);
            else
                error = unless_old(edit, version, XMUL_OK);
            if (error) {
                refuse(edit, blob, cut, cut, error);
                refuse(edit, blob, cut, MAPPING_PAYLOAD, error);
                continue;
            }
            uint8_t *block = boxed(blob, cut, MAPPING_PAYLOAD);
            unsigned size = cut;
            assert(apply(edit, block, &size, MAPPING_PAYLOAD, PAD_M1, 1) == XMUL_OK);
            expect_read_back(edit, block, size, PAD_M1, 1);
            free(block);
        }
    }

    /* Counts of activators and macros the profile has no room for. */
    static Blob damaged;
    for (unsigned field = 2; field < 6; ++field) {
        damaged = *blob;
        damaged.bytes[XMUL_LAYERS + field] = UINT8_MAX;
        for (unsigned edit = 0; edit < EDITS; ++edit)
            refuse(edit, &damaged, damaged.size, damaged.size,
                   unless_old(edit, version, XMUL_TRUNCATED));
    }
    damaged = *blob;
    damaged.bytes[XMUL_GLOBAL] = UINT8_MAX;
    refuse(SET_GRIP, &damaged, damaged.size, damaged.size,
           unless_old(SET_GRIP, version, XMUL_TRUNCATED));

    /* Without a layer there is nothing to bind in. */
    damaged.bytes[XMUL_GLOBAL] = 0;
    for (unsigned edit = SET_BUTTON; edit <= SET_STICK; ++edit)
        refuse(edit, &damaged, damaged.size, MAPPING_PAYLOAD, XMUL_UNSUPPORTED);
}

static void check_edit_refusals(void)
{
    static Blob blob;
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version)
        check_edit_truncation(&blob, version);

    /* Unknown versions and a wrong magic. */
    for (unsigned version = 0; version <= UINT8_MAX; ++version) {
        blob.bytes[4] = version;
        if (version < FIRST_VERSION || version > LAST_VERSION)
            for (unsigned edit = 0; edit < EDITS; ++edit)
                refuse(edit, &blob, blob.size, MAPPING_PAYLOAD, XMUL_UNSUPPORTED);
    }
    blob.bytes[4] = LAST_VERSION;
    blob.bytes[3] ^= 1;
    for (unsigned edit = 0; edit < EDITS; ++edit)
        refuse(edit, &blob, blob.size, MAPPING_PAYLOAD, XMUL_BAD_HEADER);
    blob.bytes[3] ^= 1;

    /* A source that is no key, a direction that is none, no data. */
    unsigned size = blob.size;
    uint8_t *block = boxed(&blob, size, MAPPING_PAYLOAD);
    for (unsigned source = KEY_COUNT; source <= UINT8_MAX; ++source)
        for (unsigned edit = SET_BUTTON; edit <= SET_STICK; ++edit)
            assert(apply(edit, block, &size, MAPPING_PAYLOAD, source, 1) == XMUL_BAD_ARGUMENT);
    for (unsigned direction = 8; direction <= UINT8_MAX; ++direction)
        assert(xmul_set_stick(block, &size, MAPPING_PAYLOAD, PAD_M1, direction) ==
               XMUL_BAD_ARGUMENT);
    assert(xmul_set_grip(NULL, &size, MAPPING_PAYLOAD, 1) == XMUL_BAD_ARGUMENT);
    assert(xmul_set_grip(block, NULL, MAPPING_PAYLOAD, 1) == XMUL_BAD_ARGUMENT);
    assert(size == blob.size && !memcmp(block, blob.bytes, size));
    free(block);
    puts("Refusal to edit damaged, truncated and unknown profiles passed");
}

/* A first layer of `count` activators of another source with `bindings`
 * bindings between them. */
static void crowded(Blob *blob, unsigned count, unsigned bindings)
{
    begin(blob, LAST_VERSION, 1);
    layer(blob, 0, count, 0);
    for (unsigned i = 0; i < count; ++i) {
        unsigned share = bindings > UINT8_MAX ? UINT8_MAX : bindings;
        activator(blob, PAD_M2, share);
        for (unsigned n = 0; n < share; ++n)
            binding(blob, 0, ACTION_KEY, n, i);
        bindings -= share;
    }
    assert(!bindings);
    PUT(blob, 0, 0, 0, 0, 255, 0);
}

/* An edit assembles the records it keeps in 2048 bytes. */
enum { SCRATCH = 2048, NEW_ACTIVATOR = 4 + 1 + 4, GRIP_RECORDS = 2 * 14 + 2 };

static void expect_room(Edit edit, const Blob *blob, unsigned grown)
{
    uint8_t *block = boxed(blob, blob->size, grown);
    unsigned size = blob->size;
    assert(apply(edit, block, &size, grown, PAD_M1, 1) == XMUL_OK && size == grown);
    expect_read_back(edit, block, size, PAD_M1, 1);
    free(block);
}

static void check_crowded(void)
{
    static Blob blob;
    for (unsigned edit = SET_BUTTON; edit <= SET_STICK; ++edit) {
        /* A layer holds 32 activators, the new one included. */
        crowded(&blob, 31, 40);
        expect_room(edit, &blob, blob.size + NEW_ACTIVATOR);
        crowded(&blob, 32, 40);
        refuse(edit, &blob, blob.size, MAPPING_PAYLOAD, XMUL_NO_SPACE);

        /* 31 of them with 383 bindings and the new one fill the buffer to
         * the last byte. */
        assert(31 * 4 + 383 * 5 + NEW_ACTIVATOR == SCRATCH);
        crowded(&blob, 31, 383);
        expect_room(edit, &blob, blob.size + NEW_ACTIVATOR);
        for (unsigned bindings = 384; bindings < 700; ++bindings) {
            crowded(&blob, 31, bindings);
            refuse(edit, &blob, blob.size, MAPPING_PAYLOAD, XMUL_NO_SPACE);
        }
    }

    /* The curves go through the same buffer: the ones that stay, the two new
     * ones and the terminator. */
    for (unsigned last = 0; last < 40; ++last) {
        static const uint8_t filler[250] = {1, 2, 3};
        begin(&blob, LAST_VERSION, 0);
        for (unsigned i = 0; i < 8; ++i) {
            PUT(&blob, 100, sizeof filler);
            put(&blob, filler, sizeof filler);
        }
        PUT(&blob, 101, last);
        put(&blob, filler, last);
        if (blob.size - XMUL_LAYERS + GRIP_RECORDS > SCRATCH)
            refuse(SET_GRIP, &blob, blob.size, MAPPING_PAYLOAD, XMUL_NO_SPACE);
        else
            expect_room(SET_GRIP, &blob, blob.size + GRIP_RECORDS);
    }
    puts("Limits on the activators of a layer and on the size of an edit passed");
}

/* Reads and edits a profile that may be damaged. Everything stays inside the
 * block, and an edit either works and reads back or changes nothing. */
static void survive(const Blob *blob)
{
    enum { SPARE = 40 };
    uint8_t *block = boxed(blob, blob->size, blob->size);
    CheckedMapping checked;
    if (check_blob(block, blob->size, &checked)) {
        assert(checked.end <= blob->size && checked.layer_count <= XMUL_MAX_LAYERS);
        for (unsigned i = 0; i < checked.layer_count; ++i)
            assert(checked.layers[i] >= block + XMUL_LAYERS &&
                   checked.layers[i] < block + checked.end);
    }
    for (unsigned source = 0; source < KEY_COUNT; ++source) {
        Binding kind = 99;
        XmulError error = xmul_binding(block, blob->size, source, &kind, NULL);
        assert(error ? kind == BINDING_NONE : kind <= BINDING_STICK);
    }
    free(block);

    for (unsigned edit = 0; edit < EDITS; ++edit) {
        unsigned limit = blob->size + SPARE, size = blob->size;
        block = boxed(blob, size, limit);
        if (apply(edit, block, &size, limit, PAD_M1, 1) == XMUL_OK) {
            assert(size <= limit);
            expect_read_back(edit, block, size, PAD_M1, 1);
        } else {
            assert(size == blob->size && !memcmp(block, blob->bytes, size));
        }
        free(block);
    }
}

/* The checks before a load note where each layer starts and where the last
 * one ends, and refuse a blob that ends inside a layer. */
static void check_located_layers(void)
{
    static Blob blob;
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version) {
        begin(&blob, version, 2);
        layer(&blob, 0, 1, EXTRA_MACROS);
        activator(&blob, PAD_M1, 1);
        binding(&blob, 0, ACTION_KEY, 4, 0);
        extras(&blob);
        unsigned second = blob.size;
        second_layer(&blob);
        unsigned end = blob.size;
        end_curves(&blob);

        uint8_t *block = boxed(&blob, blob.size, blob.size);
        CheckedMapping checked;
        assert(check_blob(block, blob.size, &checked));
        assert(checked.data == block && checked.size == blob.size);
        assert(checked.version == version && checked.layer_count == 2);
        assert(checked.layers[0] == block + XMUL_LAYERS && checked.layers[1] == block + second);
        assert(!checked.layers[2] && !checked.layers[3] && checked.end == end);
        free(block);

        for (unsigned size = 0; size < end; ++size) {
            block = boxed(&blob, size, size);
            assert(!check_blob(block, size, &checked));
            free(block);
        }
    }
    puts("Layer positions and blobs cut inside a layer passed");
}

static void check_damage(void)
{
    static Blob blob;
    static const uint8_t values[] = {0, 1, 2, 4, 5, 8, 9, 32, 127, 128, 254, 255};
    for (unsigned version = FIRST_VERSION; version <= LAST_VERSION; ++version) {
        begin(&blob, version, 2);
        layer(&blob, 0, 2, EXTRA_MACROS);
        activator(&blob, PAD_M1, 1);
        binding(&blob, 0, ACTION_KEY, 4, 0);
        activator(&blob, PAD_M2, 1);
        binding(&blob, 0, ACTION_BUTTON, PAD_A, 0);
        rest_of_profile(&blob);
        for (unsigned at = 0; at < blob.size; ++at) {
            uint8_t original = blob.bytes[at];
            for (unsigned i = 0; i < ARRAY_SIZE(values); ++i) {
                blob.bytes[at] = values[i];
                survive(&blob);
            }
            blob.bytes[at] = original;
        }
    }
    puts("Profiles with any one byte replaced passed");
}

int main(void)
{
    check_reading();
    check_read_refusals();
    check_binding_edits();
    check_grip_edits();
    check_edit_refusals();
    check_crowded();
    check_located_layers();
    check_damage();
    return 0;
}
