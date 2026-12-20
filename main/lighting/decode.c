#include "lighting/decode.h"
#include "base/bytes.h"
#include "base/crc.h"
#include "lighting/animation.h"
#include "lighting/record.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    LightMode mode;
    uint8_t brightness, speed, count;
    const Color *colors;
} Lighting;

enum {
    MAGIC_SIZE = 4,
    RECORD_VERSION = 2,
    /* The header and the checksum that follows the body. */
    RECORD_OVERHEAD = sizeof(LightHeader) + sizeof(uint16_t),
    /* The length and CRC in front of a stored record. */
    WRAPPER_SIZE = offsetof(DefaultLighting, header),
    /* The byte after the colors of a palette. */
    VIBRATION_SIZE = 1,
    MAX_COLORS = 8,
};

_Static_assert(sizeof(Animation) == 320, "LED animation layout");

static const Color rainbow[LED_COUNT] = {
    {255, 0, 0},   {255, 96, 0},  {255, 192, 0}, {160, 255, 0}, {0, 255, 0},
    {0, 255, 160}, {0, 192, 255}, {0, 64, 255},  {96, 0, 255},  {224, 0, 255},
};

static const Color gradient[FRAME_COUNT * LED_COUNT] = {
    {159, 0, 96},  {182, 0, 73},  {212, 0, 43},  {255, 0, 0},   {212, 42, 0},  {182, 73, 0},
    {159, 96, 0},  {142, 113, 0}, {128, 128, 0}, {113, 142, 0}, {113, 0, 142}, {128, 0, 128},
    {142, 0, 113}, {159, 0, 96},  {182, 0, 73},  {212, 0, 43},  {255, 0, 0},   {212, 42, 0},
    {182, 73, 0},  {159, 96, 0},  {42, 0, 213},  {73, 0, 182},  {96, 0, 159},  {113, 0, 142},
    {128, 0, 128}, {142, 0, 113}, {159, 0, 96},  {182, 0, 73},  {212, 0, 43},  {255, 0, 0},
    {0, 73, 182},  {0, 43, 212},  {0, 0, 255},   {42, 0, 213},  {73, 0, 182},  {96, 0, 159},
    {113, 0, 142}, {128, 0, 128}, {142, 0, 113}, {159, 0, 96},  {0, 128, 128}, {0, 113, 142},
    {0, 96, 159},  {0, 73, 182},  {0, 43, 212},  {0, 0, 255},   {42, 0, 213},  {73, 0, 182},
    {96, 0, 159},  {113, 0, 142}, {0, 182, 73},  {0, 159, 96},  {0, 142, 113}, {0, 128, 128},
    {0, 113, 142}, {0, 96, 159},  {0, 73, 182},  {0, 43, 212},  {0, 0, 255},   {42, 0, 213},
    {43, 212, 0},  {0, 255, 0},   {0, 213, 42},  {0, 182, 73},  {0, 159, 96},  {0, 142, 113},
    {0, 128, 128}, {0, 113, 142}, {0, 96, 159},  {0, 73, 182},  {113, 142, 0}, {96, 159, 0},
    {73, 182, 0},  {43, 212, 0},  {0, 255, 0},   {0, 213, 42},  {0, 182, 73},  {0, 159, 96},
    {0, 142, 113}, {0, 128, 128}, {159, 96, 0},  {142, 113, 0}, {128, 128, 0}, {113, 142, 0},
    {96, 159, 0},  {73, 182, 0},  {43, 212, 0},  {0, 255, 0},   {0, 213, 42},  {0, 182, 73},
    {255, 0, 0},   {212, 42, 0},  {182, 73, 0},  {159, 96, 0},  {142, 113, 0}, {128, 128, 0},
    {113, 142, 0}, {96, 159, 0},  {73, 182, 0},  {43, 212, 0},
};

static bool has_magic(const uint8_t *data)
{
    return memcmp(data, "LGHT", MAGIC_SIZE) == 0;
}

/* Both checksums inside an LGHT record are the plain sum of the bytes they
 * cover, modulo 65536. */
static uint16_t checksum(const uint8_t *data, uint16_t size)
{
    uint16_t sum = 0;
    for (uint16_t i = 0; i < size; ++i)
        sum += data[i];
    return sum;
}

/* Model presets contain a bare LGHT record. Stored profiles add a size and CRC
 * in front: the size counts the whole wrapped record, the CRC covers what
 * follows the two. Steps over them when they are there and right. */
static bool unwrap_record(const uint8_t **data, uint16_t *size)
{
    const uint8_t *record = *data;
    if (!record || *size < MAGIC_SIZE)
        return false;
    if (has_magic(record))
        return true;
    if (*size < RECORD_OVERHEAD + WRAPPER_SIZE)
        return false;
    uint16_t length = get_le16(record + offsetof(DefaultLighting, length));
    uint16_t crc = get_le16(record + offsetof(DefaultLighting, crc));
    if (length != *size || crc != crc16(record + WRAPPER_SIZE, *size - WRAPPER_SIZE))
        return false;
    *data += WRAPPER_SIZE;
    *size -= WRAPPER_SIZE;
    return true;
}

/* The header's checksum covers the fields in front of it. The length it gives
 * is the body's alone and has to account for the whole record. */
static bool check_header(const uint8_t *data, uint16_t size, uint16_t *length)
{
    if (size < RECORD_OVERHEAD || !has_magic(data) ||
        get_le16(data + offsetof(LightHeader, version)) != RECORD_VERSION)
        return false;
    const uint16_t header_size = offsetof(LightHeader, checksum);
    if (checksum(data, header_size) != get_le16(data + header_size))
        return false;

    uint32_t body_size = get_le32(data + offsetof(LightHeader, size));
    if (body_size > UINT16_MAX || (uint16_t)(body_size + RECORD_OVERHEAD) != size)
        return false;
    *length = (uint16_t)body_size;
    return true;
}

static bool parse_palette(const PaletteBody *body, uint16_t length, Lighting *lighting)
{
    if (length < sizeof *body + VIBRATION_SIZE || !body->count || body->count > MAX_COLORS)
        return false;
    lighting->brightness = body->brightness;
    lighting->speed = body->speed;
    lighting->count = body->count;
    lighting->colors = body->colors;
    return length == sizeof *body + body->count * sizeof(Color) + VIBRATION_SIZE;
}

/* The body is followed by its own checksum. Its first byte is the mode, which
 * the rest of its layout depends on. */
static bool parse_body(const uint8_t *body, uint16_t length, Lighting *lighting)
{
    if (checksum(body, length) != get_le16(body + length))
        return false;

    memset(lighting, 0, sizeof(*lighting));
    lighting->mode = (LightMode)body[0];
    switch (lighting->mode) {
        case LIGHT_OFF:
            return length == sizeof(OffBody);
        case LIGHT_SOLID: {
            const SolidBody *solid = (const SolidBody *)body;
            if (length != sizeof *solid)
                return false;
            lighting->brightness = solid->brightness;
            lighting->count = 1;
            lighting->colors = &solid->color;
            return true;
        }
        case LIGHT_PULSE:
        case LIGHT_FADE:
            return parse_palette((const PaletteBody *)body, length, lighting);
        case LIGHT_RAINBOW:
        case LIGHT_GRADIENT: {
            const MovingBody *moving = (const MovingBody *)body;
            if (length != sizeof *moving)
                return false;
            lighting->brightness = moving->brightness;
            lighting->speed = moving->speed;
            return true;
        }
        default:
            return false;
    }
}

static bool read_lighting(const uint8_t *data, uint16_t size, Lighting *lighting)
{
    uint16_t length;
    if (!unwrap_record(&data, &size) || !check_header(data, size, &length))
        return false;
    return parse_body(data + sizeof(LightHeader), length, lighting);
}

static uint8_t interval(uint8_t speed)
{
    if (!speed)
        speed = 1;
    if (speed > 100)
        speed = 100;
    uint8_t period = 10 - speed / 10;
    return period ? period : 1;
}

static Color scale(Color color, uint8_t brightness)
{
    if (brightness > 100)
        brightness = 100;
    return (Color){
        color.red * brightness / 100u,
        color.green * brightness / 100u,
        color.blue * brightness / 100u,
    };
}

static Color fade(const Lighting *lighting, uint8_t frame, uint16_t cycle)
{
    /* One palette step takes FRAME_COUNT units. Interpolate across the wrap too. */
    uint16_t phase = frame * lighting->count % cycle;
    uint16_t right = phase % FRAME_COUNT;
    uint8_t first = phase / FRAME_COUNT;
    uint8_t next = (first + 1) % lighting->count;
    uint16_t left = FRAME_COUNT - right;
    Color a = lighting->colors[first], b = lighting->colors[next];
    return (Color){
        (a.red * left + b.red * right) / FRAME_COUNT,
        (a.green * left + b.green * right) / FRAME_COUNT,
        (a.blue * left + b.blue * right) / FRAME_COUNT,
    };
}

bool decode_lighting(const uint8_t *data, uint16_t size, Animation *out)
{
    Lighting lighting;
    if (!out || !read_lighting(data, size, &lighting))
        return false;

    memset(out, 0, sizeof(*out));
    out->format = 3;
    out->last_frame = FRAME_COUNT - 1;
    out->interval = interval(lighting.speed);
    out->brightness = 100;
    out->led_count = LED_COUNT;

    switch (lighting.mode) {
        case LIGHT_OFF:
            return true;
        case LIGHT_SOLID: {
            Color color = scale(lighting.colors[0], lighting.brightness);
            for (uint8_t i = 0; i < FRAME_COUNT; ++i)
                for (uint8_t led = 0; led < LED_COUNT; ++led)
                    out->frames[i][led] = color;
            return true;
        }
        case LIGHT_PULSE:
            for (uint8_t i = 0; i < FRAME_COUNT; ++i) {
                uint8_t amount = i <= FRAME_COUNT / 2 ? 20 * i : 20 * (FRAME_COUNT - i);
                uint8_t brightness = lighting.brightness * amount / 100u;
                uint8_t index = i % lighting.count;
                for (uint8_t led = 0; led < LED_COUNT; ++led)
                    out->frames[i][led] = scale(lighting.colors[index], brightness);
            }
            return true;
        case LIGHT_FADE: {
            uint16_t cycle = lighting.count * FRAME_COUNT;
            for (uint8_t i = 0; i < FRAME_COUNT; ++i) {
                Color color = fade(&lighting, i, cycle);
                Color result = scale(color, lighting.brightness);
                for (uint8_t led = 0; led < LED_COUNT; ++led)
                    out->frames[i][led] = result;
            }
            return true;
        }
        case LIGHT_RAINBOW:
            for (uint8_t i = 0; i < FRAME_COUNT; ++i)
                for (unsigned led = 0; led < LED_COUNT; ++led) {
                    uint8_t index = (i + led) % LED_COUNT;
                    Color color = rainbow[index];
                    out->frames[i][led] = scale(color, lighting.brightness);
                }
            return true;
        case LIGHT_GRADIENT:
            out->interval = 4;
            out->brightness = 20;
            out->gradient = 1;
            memset(out->mask, 0xff, sizeof(out->mask));
            memcpy(out->frames, gradient, sizeof(gradient));
            return true;
        default:
            return false;
    }
}
