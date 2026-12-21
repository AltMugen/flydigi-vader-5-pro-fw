/* The upgrade of an XMUL 6 to 9 profile that maps tilt to a stick. One
 * description of a profile is written out twice, once in its own version and
 * once as XMUL 10, and the second has to be what the upgrade of the first
 * gives. The check of the envelope around a profile is tried here too. Every
 * profile sits in a heap block of its exact size, so the sanitizers stop the
 * test on any access outside it. */
#include "base/util.h"
#include "mapping/action.h"
#include "mapping/format.h"
#include "mapping/pad_keys.h"
#include "mapping/xmul.h"
#include "profile/cache.h"
#include "profile/convert.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Nothing here goes to flash: of the profile cache only the check of a record
 * is used. */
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

enum { UNTOUCHED = 0x5a5a5a5a, GUARD = 0x5a };

typedef struct {
    uint8_t bytes[4096];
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

/* Version 8 gave an action its fourth byte. */
static void action(Blob *blob, unsigned type, unsigned a, unsigned b)
{
    PUT(blob, type, a, b);
    if (blob->version >= 8)
        PUT(blob, 0);
}

static void trigger_zones(Blob *blob, unsigned count)
{
    PUT(blob, 1, count);
    for (unsigned i = 0; i < count; ++i) {
        PUT(blob, 60 * i, 60 * i + 50);
        action(blob, ACTION_BUTTON, i, 61);
    }
}

/* A stick has room for eight zones whatever its count says. */
static void stick_zones(Blob *blob, unsigned count)
{
    PUT(blob, 1, 2, count);
    for (unsigned i = 0; i < 8; ++i) {
        PUT(blob, 10, 200, i);
        action(blob, ACTION_KEY, 20 + i, 62);
    }
}

/* Offsets of the fields that a damaged profile is made from. */
typedef struct {
    unsigned layer, trigger, stick; /* in the last layer, from version 7 */
    unsigned end;                   /* of the layers */
} Places;

/* The header, the activators and the macros of a layer. Each layer holds a
 * different number of them. */
static void layer_records(Blob *blob, unsigned id)
{
    unsigned activators = 1 + id % 3, macros = id % 3;
    PUT(blob, id, 0, activators, 0, macros, 0, 41, 42);
    for (unsigned i = 0; i < activators; ++i) {
        PUT(blob, PAD_M1 + i, i, 51, 52);
        for (unsigned n = 0; n < i; ++n) {
            PUT(blob, 1);
            action(blob, ACTION_BUTTON, PAD_X + n, 53);
        }
    }
    for (unsigned i = 0; i < macros; ++i) {
        PUT(blob, i + 1, 0, 10, 0, 2 * i, 0);
        for (unsigned n = 0; n < 2 * i; ++n) {
            PUT(blob, n & 1);
            action(blob, ACTION_KEY, 4 + i, 1);
            PUT(blob, 10 * n, 0);
        }
    }
}

static void layer_zones(Blob *blob, unsigned id, Places *places)
{
    if (id & 1)
        PUT(blob, 0);
    else
        trigger_zones(blob, 4 * (id / 2));
    places->trigger = blob->size;
    trigger_zones(blob, id + 1);
    places->stick = blob->size;
    stick_zones(blob, 8 - 4 * (id & 1));
    if (id & 1)
        PUT(blob, 0);
    else
        stick_zones(blob, id);
}

/* Version 7 brought the zones. */
static void layer(Blob *blob, unsigned id, Places *places)
{
    places->layer = blob->size;
    layer_records(blob, id);
    if (blob->version >= 7)
        layer_zones(blob, id, places);
}

/* The same layer as XMUL 10. One that had no zones gets four sections that
 * are all off. */
static void upgraded_layer(Blob *blob, unsigned id, unsigned from)
{
    Places unused;
    layer_records(blob, id);
    if (from >= 7)
        layer_zones(blob, id, &unused);
    else
        PUT(blob, 0, 0, 0, 0);
}

/* The legacy gyro record: a curve, the inversion, the target, gates, and in
 * the long forms the axes and the mouse margin. */
typedef struct {
    uint8_t curve[9], reserved[2];
    uint8_t invert, target;
    MotionKey keys[4];
    uint8_t axis_x, axis_y, margin;
} Gyro;

_Static_assert(sizeof(Gyro) == 24, "legacy gyro record");

static const uint8_t gyro_sizes[] = {15, 21, 23, 24};

static const Gyro plain_gyro = {
    .curve = {2, 0, 255, 255, 2, 80, 100, 200, 160},
    .reserved = {71, 72},
    .target = 1,
    .keys = {{0, PAD_LT}, {0, 255}, {0, 255}, {0, 255}},
    .axis_x = 1,
    .axis_y = 2,
    .margin = 32,
};

static void legacy_gyro(Blob *blob, const Gyro *gyro, unsigned size)
{
    PUT(blob, 5, size);
    put(blob, (const uint8_t *)gyro, size);
}

/* The record that takes its place. */
typedef struct {
    uint8_t axis_x, axis_y, invert, key_count;
    MotionKey keys[2];
} Tilt;

static void tilt(Blob *blob, const Gyro *gyro, const Tilt *expected)
{
    PUT(blob, 33, 18, expected->axis_x, expected->axis_y, 0, expected->invert);
    put(blob, gyro->curve, sizeof gyro->curve);
    PUT(blob, expected->key_count, expected->keys[0].mode, expected->keys[0].key,
        expected->keys[1].mode, expected->keys[1].key);
}

static void curve_before(Blob *blob)
{
    PUT(blob, CURVE_LEFT_STICK, 12, 0, 0, 255, 255, 1, 80, 90, 0, 0, 0, 0, 4);
}

static void curve_after(Blob *blob)
{
    PUT(blob, CURVE_RT, 0);
    PUT(blob, 77, 3, 1, 2, 3); /* a tag nobody knows */
}

static void end(Blob *blob)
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

static void expect_upgrade(const Blob *from, const Blob *expected)
{
    unsigned size = from->size;
    unsigned room = expected->size > size ? expected->size : size;
    unsigned written = UNTOUCHED;
    uint8_t *source = boxed(from, size, size);
    uint8_t *out = boxed(from, 0, room);

    /* Measured only, into another buffer, then in place. */
    assert(convert_mapping(source, size, NULL, room, &written) == CONVERT_UPGRADED);
    assert(written == expected->size);
    written = UNTOUCHED;
    assert(convert_mapping(source, size, out, room, &written) == CONVERT_UPGRADED);
    assert(written == expected->size && !memcmp(out, expected->bytes, written));
    assert(!memcmp(source, from->bytes, size));
    memset(out, GUARD, room);
    memcpy(out, from->bytes, size);
    written = UNTOUCHED;
    assert(convert_mapping(out, size, out, room, &written) == CONVERT_UPGRADED);
    assert(written == expected->size && !memcmp(out, expected->bytes, written));

    /* What comes out needs no upgrade. */
    written = UNTOUCHED;
    assert(convert_mapping(out, expected->size, NULL, room, &written) == CONVERT_UNCHANGED);
    assert(written == expected->size);

    /* With one byte less both a measurement and a conversion are refused,
     * and the profile in the buffer stays. */
    memset(out, GUARD, room);
    memcpy(out, from->bytes, size);
    written = UNTOUCHED;
    assert(convert_mapping(source, size, NULL, room - 1, &written) == CONVERT_NO_ROOM);
    assert(convert_mapping(out, size, out, room - 1, &written) == CONVERT_NO_ROOM);
    assert(written == UNTOUCHED && !memcmp(out, from->bytes, size));
    free(source);
    free(out);
}

/* Nothing is converted, and nothing but `written` can change. */
static void expect_result(const Blob *blob, unsigned size, ConvertResult result)
{
    enum { ROOM = 4096 };
    uint8_t *source = boxed(blob, size, size);
    uint8_t *out = boxed(blob, 0, ROOM);
    uint8_t *guard = boxed(blob, 0, ROOM);
    unsigned written = UNTOUCHED;
    assert(convert_mapping(source, size, out, ROOM, &written) == result);
    assert(written == (result == CONVERT_UNCHANGED ? size : UNTOUCHED));
    assert(!memcmp(source, blob->bytes, size) && !memcmp(out, guard, ROOM));
    written = UNTOUCHED;
    assert(convert_mapping(source, size, NULL, ROOM, &written) == result);
    assert(written == (result == CONVERT_UNCHANGED ? size : UNTOUCHED));
    free(source);
    free(out);
    free(guard);
}

/* A profile with this gyro record, and the XMUL 10 it should become. */
static void check_upgrade(unsigned version, unsigned layers, const Gyro *gyro, unsigned gyro_size,
                          const Tilt *expected_tilt)
{
    static Blob from, expected;
    Places places;
    begin(&from, version, layers);
    begin(&expected, 10, layers);
    for (unsigned id = 0; id < layers; ++id) {
        layer(&from, id, &places);
        upgraded_layer(&expected, id, version);
    }
    curve_before(&from);
    curve_before(&expected);
    legacy_gyro(&from, gyro, gyro_size);
    tilt(&expected, gyro, expected_tilt);
    curve_after(&from);
    curve_after(&expected);
    end(&from);
    end(&expected);
    expect_upgrade(&from, &expected);
}

/* What plain_gyro becomes. Its axes are 1 and 2, which are the ones that do
 * not turn around. */
static const Tilt plain_tilt = {
    .axis_x = 0, .axis_y = 1, .key_count = 1, .keys = {{0, PAD_LT}, {0, 255}}};

static void check_layers(void)
{
    for (unsigned version = 6; version <= 9; ++version)
        for (unsigned layers = 1; layers <= 4; ++layers)
            for (unsigned i = 0; i < ARRAY_SIZE(gyro_sizes); ++i)
                check_upgrade(version, layers, &plain_gyro, gyro_sizes[i], &plain_tilt);

    /* The bindings of the first layer read the same after the upgrade. */
    static Blob from;
    Places places;
    begin(&from, 7, 1);
    layer(&from, 2, &places); /* the one with the most activators */
    from.bytes[places.layer] = 0;
    legacy_gyro(&from, &plain_gyro, 24);
    end(&from);
    unsigned written = 0;
    uint8_t *out = boxed(&from, from.size, sizeof from.bytes);
    assert(convert_mapping(out, from.size, out, sizeof from.bytes, &written) == CONVERT_UPGRADED);
    for (unsigned source = 0; source < KEY_COUNT; ++source) {
        Binding before = 98, after = 99;
        assert(xmul_binding(from.bytes, from.size, source, &before, NULL) == XMUL_OK);
        assert(xmul_binding(out, written, source, &after, NULL) == XMUL_OK);
        assert(before == after);
        assert((before == BINDING_BUTTON) == (source == PAD_M2 || source == PAD_M3));
    }
    free(out);
    puts("Upgrade of one to four layers from versions 6 to 9 passed");
}

static void check_axes(void)
{
    /* Legacy axes count from one. X turns around on any axis but the first,
     * Y only on the first. */
    static const uint8_t turned_x[4] = {0, 0, 1, 1}, turned_y[4] = {0, 1, 0, 0};
    for (unsigned size = 23; size <= 24; ++size) {
        for (unsigned invert = 0; invert < 8; ++invert) {
            for (unsigned x = 1; x <= 3; ++x) {
                for (unsigned y = 1; y <= 3; ++y) {
                    Gyro gyro = plain_gyro;
                    gyro.axis_x = x;
                    gyro.axis_y = y;
                    gyro.invert = invert;
                    Tilt expected = plain_tilt;
                    expected.axis_x = x - 1;
                    expected.axis_y = y - 1;
                    bool right = (invert & 1) != turned_x[x];
                    bool up = (invert >> 1 & 1) != turned_y[y];
                    expected.invert = right + 2 * up;
                    check_upgrade(7, 1, &gyro, size, &expected);
                }
            }
        }
    }

    /* The short records have no axes and use the first two. */
    for (unsigned invert = 0; invert < 4; ++invert) {
        Gyro gyro = plain_gyro;
        gyro.axis_x = gyro.axis_y = 3;
        gyro.invert = invert;
        Tilt expected = plain_tilt;
        expected.invert = invert;
        check_upgrade(6, 1, &gyro, 15, &expected);
        check_upgrade(9, 1, &gyro, 21, &expected);
    }
    puts("Axes and inversion of the upgraded tilt passed");
}

static void check_keys(void)
{
    /* Any two of the four gates move to the front, in order. 255 is no key,
     * whatever its mode says. */
    for (unsigned used = 0; used < 16; ++used) {
        Gyro gyro = plain_gyro;
        Tilt expected = plain_tilt;
        expected.keys[0] = expected.keys[1] = (MotionKey){0, 255};
        unsigned count = 0;
        for (unsigned i = 0; i < 4; ++i) {
            gyro.keys[i] = (MotionKey){9, 255};
            if (!(used >> i & 1))
                continue;
            gyro.keys[i] = (MotionKey){i & 1, PAD_RT - i};
            if (count < 2)
                expected.keys[count] = gyro.keys[i];
            ++count;
        }
        expected.key_count = count;
        if (count <= 2) {
            for (unsigned i = 1; i < ARRAY_SIZE(gyro_sizes); ++i)
                check_upgrade(8, 2, &gyro, gyro_sizes[i], &expected);
        }

        /* The shortest record has the first gate only. */
        expected.key_count = used & 1;
        expected.keys[0] = used & 1 ? gyro.keys[0] : (MotionKey){0, 255};
        expected.keys[1] = (MotionKey){0, 255};
        check_upgrade(8, 2, &gyro, 15, &expected);
    }
    puts("Gate keys of the upgraded tilt passed");
}

static void gyro_profile(Blob *blob, unsigned version, const Gyro *gyro, unsigned gyro_size)
{
    Places places;
    begin(blob, version, 2);
    layer(blob, 0, &places);
    layer(blob, 1, &places);
    legacy_gyro(blob, gyro, gyro_size);
    end(blob);
}

static void refuse_gyro(const Gyro *gyro, unsigned gyro_size)
{
    static Blob blob;
    for (unsigned version = 6; version <= 9; ++version) {
        gyro_profile(&blob, version, gyro, gyro_size);
        expect_result(&blob, blob.size, CONVERT_BAD_GYRO);
    }
}

static void check_bad_gyro(void)
{
    Gyro gyro;
    for (unsigned value = 0; value <= UINT8_MAX; ++value) {
        if (value >= 1 && value <= 3)
            continue;
        gyro = plain_gyro;
        gyro.axis_x = value;
        refuse_gyro(&gyro, 23);
        gyro = plain_gyro;
        gyro.axis_y = value;
        refuse_gyro(&gyro, 24);
    }

    /* The nodes of the curve have to be in order, and the ends apart. */
    static const uint8_t bad_curves[][9] = {
        {255, 0, 255, 255, 0, 0, 0, 0, 0},    {10, 0, 9, 255, 0, 0, 0, 0, 0},
        {0, 0, 255, 255, 3, 1, 1, 2, 2},      {0, 0, 255, 255, 255, 1, 1, 2, 2},
        {10, 0, 200, 255, 1, 9, 0, 0, 0},     {10, 0, 200, 255, 1, 201, 0, 0, 0},
        {10, 0, 200, 255, 2, 50, 0, 49, 0},   {10, 0, 200, 255, 2, 50, 0, 201, 0},
        {10, 0, 200, 255, 2, 201, 0, 201, 0},
    };
    static const uint8_t good_curves[][9] = {
        {9, 0, 10, 255, 0, 0, 0, 0, 0},
        {10, 0, 200, 255, 1, 10, 0, 0, 0}, /* a point past the count is not read */
        {10, 0, 200, 255, 1, 200, 0, 3, 0},
        {10, 0, 200, 255, 2, 50, 0, 50, 0},
        {10, 255, 200, 0, 2, 10, 0, 200, 0},
    };
    for (unsigned i = 0; i < ARRAY_SIZE(gyro_sizes); ++i) {
        gyro = plain_gyro;
        for (unsigned n = 0; n < ARRAY_SIZE(bad_curves); ++n) {
            memcpy(gyro.curve, bad_curves[n], sizeof gyro.curve);
            refuse_gyro(&gyro, gyro_sizes[i]);
        }
        for (unsigned n = 0; n < ARRAY_SIZE(good_curves); ++n) {
            memcpy(gyro.curve, good_curves[n], sizeof gyro.curve);
            check_upgrade(7, 1, &gyro, gyro_sizes[i], &plain_tilt);
        }
        gyro = plain_gyro;
        for (unsigned key = KEY_COUNT; key < UINT8_MAX; ++key) {
            gyro.keys[0].key = key;
            refuse_gyro(&gyro, gyro_sizes[i]);
        }
        gyro.keys[0] = (MotionKey){2, PAD_A};
        refuse_gyro(&gyro, gyro_sizes[i]);
    }

    /* XMUL 10 has room for two gates. */
    gyro = plain_gyro;
    for (unsigned spare = 0; spare < 4; ++spare) {
        for (unsigned i = 0; i < 4; ++i)
            gyro.keys[i] = (MotionKey){0, i == spare ? 255 : PAD_M1 + i};
        refuse_gyro(&gyro, 21);
        refuse_gyro(&gyro, 24);
    }
    gyro.keys[3].key = PAD_A;
    refuse_gyro(&gyro, 23);
    puts("Legacy gyro records without an XMUL 10 form passed");
}

static void check_unchanged(void)
{
    static Blob blob;
    Places places;

    /* Other versions are passed through without a look at the rest. */
    for (unsigned version = 0; version <= UINT8_MAX; ++version) {
        if (version >= 6 && version <= 9)
            continue;
        gyro_profile(&blob, version, &plain_gyro, 24);
        expect_result(&blob, blob.size, CONVERT_UNCHANGED);
        expect_result(&blob, 8, CONVERT_UNCHANGED);
    }
    for (unsigned version = 6; version <= 9; ++version) {
        /* So is a gyro with another target, even a broken one. */
        for (unsigned target = 0; target <= UINT8_MAX; ++target) {
            Gyro gyro = plain_gyro;
            gyro.target = target;
            gyro.axis_x = 0;
            gyro_profile(&blob, version, &gyro, 24);
            expect_result(&blob, blob.size, target == 1 ? CONVERT_BAD_GYRO : CONVERT_UNCHANGED);
            expect_result(&blob, blob.size - 2,
                          target == 1 ? CONVERT_MALFORMED : CONVERT_UNCHANGED);
        }
        /* And a profile without a gyro record, with a terminator or not. */
        begin(&blob, version, 1);
        layer(&blob, 0, &places);
        expect_result(&blob, blob.size, CONVERT_UNCHANGED);
        curve_before(&blob);
        expect_result(&blob, blob.size, CONVERT_UNCHANGED);
        end(&blob);
        expect_result(&blob, blob.size, CONVERT_UNCHANGED);
    }
    puts("Profiles that need no upgrade passed");
}

static void expect_damage(const Blob *blob, unsigned at, uint8_t value)
{
    static Blob damaged;
    damaged = *blob;
    assert(damaged.bytes[at] != value);
    damaged.bytes[at] = value;
    expect_result(&damaged, damaged.size, CONVERT_MALFORMED);
}

static void check_malformed(void)
{
    static Blob blob;
    Places places = {0};

    for (unsigned version = 6; version <= 9; ++version) {
        begin(&blob, version, 2);
        layer(&blob, 0, &places);
        layer(&blob, 1, &places);
        places.end = blob.size;
        curve_before(&blob);
        unsigned gyro = blob.size;
        legacy_gyro(&blob, &plain_gyro, 24);
        curve_after(&blob);
        end(&blob);

        /* Cut short at every length. Up to the gyro record the profile needs
         * no upgrade, as long as it is cut between two records. */
        for (unsigned cut = 0; cut < blob.size; ++cut)
            expect_result(&blob, cut,
                          cut == places.end || cut == gyro ? CONVERT_UNCHANGED : CONVERT_MALFORMED);

        /* The magic, the upper bytes of the version, the slot count, the
         * layer count and the layers' numbers. */
        for (unsigned at = 0; at < 8; ++at)
            if (at != 4)
                expect_damage(&blob, at, 9);
        static const uint8_t counts[] = {0, 5, 255};
        for (unsigned i = 0; i < ARRAY_SIZE(counts); ++i) {
            expect_damage(&blob, 8, counts[i]);
            expect_damage(&blob, XMUL_GLOBAL, counts[i]);
        }
        expect_damage(&blob, XMUL_LAYERS, 1);
        expect_damage(&blob, places.layer, 0);
        expect_damage(&blob, places.layer, 2);

        /* More activators, macros or bindings than there is room for. */
        for (unsigned field = 2; field < 6; ++field) {
            expect_damage(&blob, XMUL_LAYERS + field, 255);
            expect_damage(&blob, places.layer + field, 255);
        }
        expect_damage(&blob, XMUL_MAPPINGS + 1, 255);

        /* A zone section is on or off, and its count has a limit. */
        if (version >= 7) {
            expect_damage(&blob, places.trigger, 2);
            expect_damage(&blob, places.trigger + 1, 5);
            expect_damage(&blob, places.trigger + 1, 255);
            expect_damage(&blob, places.stick, 255);
            expect_damage(&blob, places.stick + 2, 9);
        }

        /* A record longer than the rest, a gyro of another length, a second
         * gyro, and the tags XMUL 10 brought. */
        expect_damage(&blob, places.end + 1, 255);
        for (unsigned size = 0; size <= UINT8_MAX; ++size)
            if (size != 15 && size != 21 && size != 23 && size != 24)
                expect_damage(&blob, gyro + 1, size);
        expect_damage(&blob, places.end, 33);
        expect_damage(&blob, places.end, 34);
        expect_damage(&blob, places.end, 35);
        unsigned size = blob.size;
        blob.size -= 2;
        legacy_gyro(&blob, &plain_gyro, 15);
        end(&blob);
        expect_result(&blob, blob.size, CONVERT_MALFORMED);

        /* The terminator is empty and the last thing in the profile. */
        blob.size = size - 2;
        PUT(&blob, 255, 1, 0);
        expect_result(&blob, blob.size, CONVERT_MALFORMED);
        blob.size = size - 2;
        PUT(&blob, 255, 0, 0);
        expect_result(&blob, blob.size, CONVERT_MALFORMED);
        blob.size = places.end;
        end(&blob);
        legacy_gyro(&blob, &plain_gyro, 24);
        end(&blob);
        expect_result(&blob, blob.size, CONVERT_MALFORMED);
    }
    puts("Refusal of damaged and truncated profiles passed");
}

/* Whatever a profile holds, the conversion stays inside the block, needs the
 * room it has measured, and gives the same in place as into another one. */
static void survive(const Blob *blob)
{
    enum { LIMIT = 4096 };
    unsigned size = blob->size, measured = UNTOUCHED;
    uint8_t *source = boxed(blob, size, size);
    ConvertResult result = convert_mapping(source, size, NULL, LIMIT, &measured);
    if (result == CONVERT_UPGRADED) {
        unsigned room = measured > size ? measured : size;
        uint8_t *out = boxed(blob, 0, room), *same = boxed(blob, size, room);
        unsigned written = UNTOUCHED;
        assert(convert_mapping(source, size, out, room, &written) == CONVERT_UPGRADED);
        assert(written == measured);
        written = UNTOUCHED;
        assert(convert_mapping(same, size, same, room, &written) == CONVERT_UPGRADED);
        assert(written == measured && !memcmp(out, same, measured));
        assert(out[4] == 10 && !memcmp(out, source, 4));
        assert(out[measured - 2] == 255 && !out[measured - 1]);
        free(out);
        free(same);
    } else {
        assert(result == CONVERT_UNCHANGED || result == CONVERT_MALFORMED ||
               result == CONVERT_BAD_GYRO);
        assert(measured == (result == CONVERT_UNCHANGED ? size : UNTOUCHED));
    }
    assert(!memcmp(source, blob->bytes, size));
    free(source);
}

static void check_damage(void)
{
    static Blob blob;
    static const uint8_t values[] = {0, 1, 2, 5, 8, 9, 33, 127, 128, 254, 255};
    for (unsigned version = 6; version <= 9; ++version) {
        gyro_profile(&blob, version, &plain_gyro, 24);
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

/* The length, the CRC and the magic of a record, for payloads of any bytes
 * around the shortest and the longest one that is accepted. */
static void check_envelope(void)
{
    static const uint16_t lengths[] = {0, 1, 3, 4, 13, 178, 255, 256, 4092, 4093};
    srand(7228);
    for (unsigned i = 0; i < ARRAY_SIZE(lengths); ++i) {
        uint16_t length = lengths[i], size = length + MAPPING_HEADER;
        uint8_t *record = malloc(size), *payload = record + MAPPING_HEADER;
        assert(record);
        for (unsigned at = 0; at < length; ++at)
            payload[at] = at < 4 ? XMUL_MAGIC[at] : rand();
        seal_mapping(record, length);
        bool valid = length >= 4 && length <= MAPPING_PAYLOAD;
        assert(check_mapping(record, size) == (valid ? MAP_OK : MAP_SIZE));
        if (valid) {
            /* A byte of the length, the CRC, the magic and the payload's end. */
            const unsigned damaged[] = {0, 2, 4, size - 1};
            for (unsigned j = 0; j < ARRAY_SIZE(damaged); ++j) {
                record[damaged[j]] ^= 1;
                assert(check_mapping(record, size) == (damaged[j] == 0 ? MAP_SIZE : MAP_INVALID));
                record[damaged[j]] ^= 1;
            }
        }
        free(record);
    }
    puts("Mapping signature, length and CRC-16 checks passed");
}

int main(void)
{
    check_envelope();
    check_layers();
    check_axes();
    check_keys();
    check_bad_gyro();
    check_unchanged();
    check_malformed();
    check_damage();
    return 0;
}
