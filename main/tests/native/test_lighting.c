/* Lighting records decoded into the frames the display board plays, built
 * for and run on the build machine. Records live in exactly sized heap
 * blocks, so that the address sanitizer sees any read past their end. */
#include "base/crc.h"
#include "lighting/animation.h"
#include "lighting/decode.h"
#include "lighting/presets.h"
#include "lighting/record.h"
#include "profile/live_lighting.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ORANGE_MODEL = 0x90, CORAL_MODEL = 0x91, PLAIN_MODEL = 0x82 };

typedef struct {
    uint8_t *data;
    uint16_t size;
} Record;

static uint16_t sum(const uint8_t *data, unsigned size)
{
    uint16_t total = 0;
    for (unsigned i = 0; i < size; ++i)
        total += data[i];
    return total;
}

/* An LGHT record around a body; wrapped adds the length and CRC that a
 * stored profile carries in front. */
static Record build(const uint8_t *body, unsigned length, int wrapped)
{
    unsigned bare = 12 + length + 2, offset = wrapped ? 4 : 0;
    Record record = {malloc(offset + bare), offset + bare};
    assert(record.data);
    uint8_t *p = record.data + offset;
    memcpy(p, "LGHT", 4);
    p[4] = 2;
    p[5] = 0;
    p[6] = length;
    p[7] = p[8] = p[9] = 0;
    uint16_t header = sum(p, 10);
    p[10] = header;
    p[11] = header >> 8;
    memcpy(p + 12, body, length);
    uint16_t check = sum(body, length);
    p[12 + length] = check;
    p[13 + length] = check >> 8;
    if (wrapped) {
        record.data[0] = record.size;
        record.data[1] = record.size >> 8;
        uint16_t crc = crc16(record.data + 4, record.size - 4);
        record.data[2] = crc;
        record.data[3] = crc >> 8;
    }
    return record;
}

static bool decode(const uint8_t *body, unsigned length, int wrapped, Animation *out)
{
    Record record = build(body, length, wrapped);
    bool ok = decode_lighting(record.data, record.size, out);
    free(record.data);
    return ok;
}

static int same(Color a, Color b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

static void expect_all(const Animation *animation, unsigned frame, Color color)
{
    for (unsigned led = 0; led < LED_COUNT; ++led) {
        Color got = animation->frames[frame][led];
        if (!same(got, color)) {
            printf("frame %u led %u is %u,%u,%u, expected %u,%u,%u\n", frame, led, got.red,
                   got.green, got.blue, color.red, color.green, color.blue);
            exit(1);
        }
    }
}

static unsigned brightest(const Animation *animation, unsigned frame)
{
    Color c = animation->frames[frame][0];
    return c.red + c.green + c.blue;
}

static void check_modes(void)
{
    Animation a;

    /* A solid colour at half brightness is that colour halved, everywhere. */
    const uint8_t solid[] = {LIGHT_SOLID, 200, 100, 50, 50, 0};
    for (int wrapped = 0; wrapped < 2; ++wrapped) {
        assert(decode(solid, sizeof solid, wrapped, &a));
        assert(a.led_count == LED_COUNT && a.last_frame == FRAME_COUNT - 1);
        for (unsigned frame = 0; frame < FRAME_COUNT; ++frame)
            expect_all(&a, frame, (Color){100, 50, 25});
    }

    /* Brightness above 100 percent is 100 percent. */
    const uint8_t bright[] = {LIGHT_SOLID, 200, 100, 50, 250, 0};
    assert(decode(bright, sizeof bright, 0, &a));
    expect_all(&a, 0, (Color){200, 100, 50});

    /* Off is dark. */
    const uint8_t off[] = {LIGHT_OFF, 0};
    assert(decode(off, sizeof off, 0, &a));
    for (unsigned frame = 0; frame < FRAME_COUNT; ++frame)
        expect_all(&a, frame, (Color){0, 0, 0});

    /* A pulse starts dark, peaks at the set brightness half way and comes
     * back the way it went. */
    const uint8_t pulse[] = {LIGHT_PULSE, 50, 40, 1, 200, 100, 0, 0};
    assert(decode(pulse, sizeof pulse, 1, &a));
    expect_all(&a, 0, (Color){0, 0, 0});
    expect_all(&a, FRAME_COUNT / 2, (Color){100, 50, 0});
    for (unsigned frame = 1; frame < FRAME_COUNT / 2; ++frame) {
        assert(brightest(&a, frame) > brightest(&a, frame - 1));
        expect_all(&a, FRAME_COUNT - frame, a.frames[frame][0]);
    }

    /* A fade between two colours starts on the first, is on the second half
     * way through and in between is a mix that moves towards it. */
    const uint8_t fade[] = {LIGHT_FADE, 100, 40, 2, 200, 0, 0, 0, 0, 100, 0};
    assert(decode(fade, sizeof fade, 1, &a));
    expect_all(&a, 0, (Color){200, 0, 0});
    expect_all(&a, FRAME_COUNT / 2, (Color){0, 0, 100});
    for (unsigned frame = 1; frame <= FRAME_COUNT / 2; ++frame) {
        assert(a.frames[frame][0].red < a.frames[frame - 1][0].red);
        assert(a.frames[frame][0].blue > a.frames[frame - 1][0].blue);
        expect_all(&a, frame, a.frames[frame][0]);
    }

    /* The rainbow moves along the strip one position per frame, and its
     * brightness scales every colour. */
    const uint8_t rainbow[] = {LIGHT_RAINBOW, 100, 40, 0}, dim[] = {LIGHT_RAINBOW, 50, 40, 0};
    Animation half;
    assert(decode(rainbow, sizeof rainbow, 1, &a) && decode(dim, sizeof dim, 1, &half));
    for (unsigned frame = 0; frame < FRAME_COUNT; ++frame) {
        for (unsigned led = 0; led < LED_COUNT; ++led) {
            Color colour = a.frames[frame][led];
            assert(same(colour, a.frames[0][(frame + led) % LED_COUNT]));
            assert(same(half.frames[frame][led],
                        (Color){colour.red / 2, colour.green / 2, colour.blue / 2}));
        }
    }
    for (unsigned led = 1; led < LED_COUNT; ++led)
        assert(!same(a.frames[0][led], a.frames[0][led - 1]));

    /* A higher speed never plays slower. */
    uint8_t previous = UINT8_MAX;
    for (unsigned speed = 0; speed <= 255; ++speed) {
        const uint8_t body[] = {LIGHT_RAINBOW, 100, speed, 0};
        assert(decode(body, sizeof body, 0, &a));
        assert(a.interval >= 1 && a.interval <= previous);
        previous = a.interval;
    }
}

static void check_rejection(void)
{
    Animation a;
    const uint8_t fade[] = {LIGHT_FADE, 100, 40, 2, 200, 0, 0, 0, 0, 100, 0};

    for (int wrapped = 0; wrapped < 2; ++wrapped) {
        Record record = build(fade, sizeof fade, wrapped);
        assert(decode_lighting(record.data, record.size, &a));

        /* Any one damaged byte is noticed. */
        for (unsigned i = 0; i < record.size; ++i) {
            for (unsigned bit = 0; bit < 8; ++bit) {
                record.data[i] ^= 1u << bit;
                assert(!decode_lighting(record.data, record.size, &a));
                record.data[i] ^= 1u << bit;
            }
        }

        /* So is a record cut short anywhere. */
        for (unsigned size = 0; size < record.size; ++size) {
            uint8_t *cut = malloc(size ? size : 1);
            memcpy(cut, record.data, size);
            assert(!decode_lighting(cut, size, &a));
            free(cut);
        }
        free(record.data);
    }

    /* A palette holds one to eight colours, and the body is as long as its
     * colour count says. */
    for (unsigned count = 0; count <= 255; ++count) {
        for (unsigned colours = 0; colours <= 9; ++colours) {
            uint8_t body[5 + 3 * 9] = {LIGHT_PULSE, 100, 40, count};
            bool ok = decode(body, 5 + 3 * colours, 1, &a);
            assert(ok == (count >= 1 && count <= 8 && colours == count));
        }
    }

    /* Modes of a fixed length accept only that length; unknown modes fail. */
    for (unsigned mode = 0; mode <= 255; ++mode) {
        for (unsigned length = 1; length <= 12; ++length) {
            uint8_t body[12] = {mode, 100, 40, 1};
            bool ok = decode(body, length, 0, &a);
            unsigned wanted = mode == LIGHT_OFF        ? 2
                              : mode == LIGHT_SOLID    ? 6
                              : mode == LIGHT_PULSE    ? 8
                              : mode == LIGHT_FADE     ? 8
                              : mode <= LIGHT_GRADIENT ? 4
                                                       : 0;
            assert(ok == (length == wanted));
        }
    }
    assert(!decode_lighting(NULL, 20, &a));
}

static void check_defaults(void)
{
    Animation a;
    uint16_t size = 0;

    /* Every model's starting record decodes. Two models start in their own
     * solid colour, the rest with the moving gradient. */
    const void *record = default_lighting(ORANGE_MODEL, &size);
    assert(decode_lighting(record, size, &a));
    expect_all(&a, 0, (Color){255, 30, 0});
    record = default_lighting(CORAL_MODEL, &size);
    assert(decode_lighting(record, size, &a));
    expect_all(&a, 0, (Color){255, 54, 60});
    for (unsigned model = 0; model <= 255; ++model) {
        record = default_lighting(model, &size);
        assert(record && size && decode_lighting(record, size, &a));
        if (model != ORANGE_MODEL && model != CORAL_MODEL)
            assert(a.gradient == 1);
    }

    /* The host sends the common default to mean "this model's own". */
    const DefaultLighting common = DEFAULT_LIGHTING;
    set_lighting(&common, sizeof common, ORANGE_MODEL);
    assert(decode_lighting(lighting_data(), lighting_size(), &a));
    expect_all(&a, 0, (Color){255, 30, 0});
    set_lighting(&common, sizeof common, PLAIN_MODEL);
    assert(decode_lighting(lighting_data(), lighting_size(), &a) && a.gradient == 1);

    /* Any other record is kept as sent. */
    const uint8_t solid[] = {LIGHT_SOLID, 10, 20, 30, 100, 0};
    Record custom = build(solid, sizeof solid, 1);
    set_lighting(custom.data, custom.size, ORANGE_MODEL);
    assert(lighting_size() == custom.size && !memcmp(lighting_data(), custom.data, custom.size));

    /* A slot with nothing stored, or with the common default stored, loads
     * as the model's own; a stored record loads as it is. */
    memset(lighting_buffer(), 0, LIGHTING_CAPACITY);
    lighting_loaded(0, CORAL_MODEL);
    assert(decode_lighting(lighting_data(), lighting_size(), &a));
    expect_all(&a, 0, (Color){255, 54, 60});
    memcpy(lighting_buffer(), &common, sizeof common);
    lighting_loaded(sizeof common, CORAL_MODEL);
    assert(decode_lighting(lighting_data(), lighting_size(), &a));
    expect_all(&a, 0, (Color){255, 54, 60});
    memcpy(lighting_buffer(), custom.data, custom.size);
    lighting_loaded(custom.size, CORAL_MODEL);
    assert(decode_lighting(lighting_data(), lighting_size(), &a));
    expect_all(&a, 0, (Color){10, 20, 30});
    free(custom.data);

    /* A record longer than the live copy is cut to it, not written past it. */
    uint8_t *large = calloc(1, 2 * LIGHTING_CAPACITY);
    set_lighting(large, 2 * LIGHTING_CAPACITY, PLAIN_MODEL);
    assert(lighting_size() == LIGHTING_CAPACITY);
    free(large);
}

int main(void)
{
    check_modes();
    check_rejection();
    check_defaults();
    puts("Lighting modes, damaged and malformed records, defaults and the live copy passed");
    return 0;
}
