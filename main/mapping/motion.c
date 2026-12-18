#include "motion.h"

MotionMapping motion_mapping;
int64_t mouse_remainder_x, mouse_remainder_y;
uint8_t tilt_previous[2], tilt_latched[2];

enum { TILT_TO_STICK = 33, STICK_TO_MOUSE, LAYER_MASK, END_MAPPING = 255 };

int load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size,
                       uint32_t version, uint8_t layers)
{
    MotionMapping config = {0};
    if (version >= 10) {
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
                if (tilt || length != 18 || item[0] > 2 || item[1] > 2 ||
                    item[2] > 1 || item[3] > 3)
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
                if (length != 3 || item[0] >= layers || item[0] >= 4 ||
                    item[1] > 15 || (item[2] & ~item[1]) || seen[item[0]]++)
                    return 0;
                config.suppressed[item[0]] = item[2];
            }
        }
    }
    motion_mapping = config;
    reset_gyro_mapping();
    return 1;
}

int gyro_mapped(void)
{
    return motion_mapping.tilt_enabled || motion_mapping.mouse_enabled;
}

void reset_gyro_mapping(void)
{
    mouse_remainder_y = 0;
    mouse_remainder_x = 0;
    memset(tilt_previous, 0, sizeof tilt_previous);
    memset(tilt_latched, 0, sizeof tilt_latched);
}
