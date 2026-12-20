#include "mapping/tilt_load.h"
#include "mapping/format.h"
#include "mapping/keys.h"
#include "mapping/tilt.h"

static int setup_gyro_curve(const uint8_t *data, Curve *curve)
{
    Curve8 raw = {0};
    if (data[4] > 2 || data[0] >= data[2])
        return 0;
    raw.start.x = data[0];
    raw.start.y = data[1];
    raw.end.x = data[2];
    raw.end.y = data[3];
    raw.count = data[4];
    uint8_t previous = raw.start.x;
    for (uint8_t i = 0; i < raw.count; ++i) {
        raw.points[i].x = data[5 + i * 2];
        raw.points[i].y = data[6 + i * 2];
        if (raw.points[i].x < previous || raw.points[i].x > raw.end.x)
            return 0;
        previous = raw.points[i].x;
    }
    expand_stick_curve(&raw, curve);
    curve->start.y = raw.start.y << 8;
    curve->end.y = raw.end.y << 8;
    if (raw.count)
        curve->points[0].y = raw.points[0].y << 8;
    if (raw.count > 1)
        curve->points[1].y = raw.points[1].y << 8;
    calc_slopes(curve);
    return 1;
}

int load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size, uint32_t version,
                       uint8_t layers)
{
    MotionMapping config = {0};
    if (xmul_has_motion_mappings(version)) {
        uint8_t seen[4] = {0};
        int tilt = 0, mouse = 0;
        for (;;) {
            if (offset >= size || size - offset < 2)
                return 0;
            uint8_t tag = data[offset], length = data[offset + 1];
            offset += 2;
            if (length > size - offset)
                return 0;
            const uint8_t *item = data + offset;
            offset += length;
            if (tag == END_MAPPING) {
                if (length || offset != size)
                    return 0;
                break;
            }
            if (tag == TILT_TO_STICK) {
                if (tilt || length != 18 || item[0] > 2 || item[1] > 2 || item[2] > 1 ||
                    item[3] > 3)
                    return 0;
                config.axis_x = item[0];
                config.axis_y = item[1];
                config.stick = item[2];
                config.invert = item[3];
                if (!setup_gyro_curve(item + 4, &config.tilt))
                    return 0;
                config.tilt_enabled = 1;
                if (item[13] != UINT8_MAX) {
                    if (item[13] > 2)
                        return 0;
                    config.gated = 1;
                    config.key_count = item[13];
                    for (uint8_t i = 0; i < config.key_count; ++i) {
                        if (item[14 + i * 2] > 1 || item[15 + i * 2] >= KEY_COUNT)
                            return 0;
                        config.toggle[i] = item[14 + i * 2];
                        config.key[i] = item[15 + i * 2];
                    }
                }
                tilt = 1;
            } else if (tag == STICK_TO_MOUSE) {
                if (mouse || length != 11 || item[0] > 1 || item[1] > 1)
                    return 0;
                if (!setup_gyro_curve(item + 2, &config.mouse))
                    return 0;
                config.mouse_enabled = 1;
                config.mouse_stick = item[0];
                config.exclusive = item[1];
                mouse = 1;
            } else if (tag == LAYER_MASK) {
                if (length != 3 || item[0] >= layers || item[0] >= 4 || item[1] > 15 ||
                    (item[2] & ~item[1]) || seen[item[0]]++)
                    return 0;
                config.suppressed[item[0]] = item[2];
            }
        }
    }
    motion_mapping = config;
    reset_gyro_mapping();
    return 1;
}
