/* What the two grip motors are given in a 1 ms step. */
#include "haptics/grips.h"
#include "base/ram_code.h"
#include "haptics/units.h"
#include "base/motors.h"
#include <string.h>

static struct {
    /* The controller's own level for each side, from grips_set_levels(). Not 0:
     * it plays instead of the host's rumble. */
    uint8_t level[SIDES];
    /* The side plays the host's rumble. channels.c sets it with the mode. */
    bool rumble[SIDES];
} grips;

/* Exact 8-bit expansion of the 13-point weak/strong grip curves. The
 * native haptics test independently checks every entry against the original
 * rounded interpolation; no change to the requested or peak motor duty.
 * Keep the lookup stateless: the 1 ms PWM/preview/lock paths stay unchanged. */
static const uint8_t grip_levels[SIDES][256] = {
    [LEFT] =
        {
            0,   5,   10,  15,  19,  24,  29,  34,  39,  44,  49,  54,  58,  63,  68,  73,
            74,  74,  75,  76,  76,  77,  77,  78,  79,  79,  80,  81,  81,  82,  82,  83,
            83,  84,  84,  84,  85,  85,  85,  86,  86,  86,  87,  87,  87,  88,  88,  89,
            89,  90,  91,  91,  92,  93,  93,  94,  95,  95,  96,  97,  97,  98,  99,  100,
            101, 102, 103, 104, 105, 106, 106, 107, 108, 109, 110, 111, 112, 113, 113, 114,
            114, 115, 115, 116, 116, 117, 117, 118, 118, 119, 119, 120, 120, 120, 121, 121,
            122, 122, 122, 123, 123, 124, 124, 124, 125, 125, 126, 126, 127, 127, 128, 129,
            129, 130, 131, 131, 132, 132, 133, 134, 134, 135, 136, 136, 137, 137, 138, 138,
            139, 139, 140, 140, 141, 141, 142, 142, 143, 143, 144, 145, 145, 146, 146, 147,
            148, 148, 149, 149, 150, 151, 151, 152, 152, 153, 154, 154, 155, 155, 156, 157,
            157, 158, 158, 159, 160, 160, 161, 162, 162, 163, 163, 164, 165, 165, 166, 166,
            167, 168, 168, 169, 169, 170, 171, 171, 172, 172, 173, 174, 174, 175, 175, 176,
            177, 177, 178, 179, 179, 180, 180, 181, 182, 182, 183, 183, 184, 185, 185, 186,
            186, 187, 188, 188, 189, 189, 190, 190, 191, 192, 192, 193, 193, 194, 195, 195,
            196, 196, 197, 198, 198, 199, 199, 200, 200, 201, 202, 202, 203, 203, 204, 205,
            205, 206, 206, 207, 208, 208, 209, 209, 210, 210, 211, 212, 212, 213, 213, 214,
        },
    [RIGHT] =
        {
            0,   7,   14,  21,  28,  35,  42,  49,  55,  62,  69,  76,  83,  90,  97,  104,
            105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120,
            121, 122, 123, 124, 125, 126, 127, 127, 128, 129, 130, 131, 132, 133, 134, 135,
            135, 136, 136, 137, 137, 138, 138, 139, 139, 140, 140, 141, 141, 142, 143, 143,
            144, 145, 145, 146, 146, 147, 148, 148, 149, 150, 150, 151, 151, 152, 153, 153,
            154, 155, 155, 156, 157, 157, 158, 159, 159, 160, 161, 161, 162, 163, 163, 164,
            165, 165, 166, 167, 167, 168, 169, 169, 170, 171, 171, 172, 173, 173, 174, 174,
            175, 175, 176, 176, 177, 177, 178, 178, 179, 179, 179, 180, 180, 181, 181, 182,
            182, 183, 183, 184, 184, 185, 185, 186, 186, 187, 187, 187, 188, 188, 189, 189,
            190, 190, 191, 191, 192, 192, 193, 193, 194, 194, 194, 195, 195, 196, 196, 197,
            197, 198, 198, 199, 199, 200, 200, 201, 201, 202, 202, 202, 203, 203, 204, 204,
            205, 205, 206, 206, 207, 207, 208, 208, 209, 209, 210, 210, 210, 211, 211, 212,
            212, 213, 213, 214, 214, 215, 215, 216, 216, 217, 217, 218, 218, 218, 219, 219,
            220, 220, 221, 221, 222, 222, 223, 223, 224, 224, 225, 225, 226, 226, 226, 227,
            227, 228, 228, 229, 229, 230, 230, 231, 231, 232, 232, 233, 233, 234, 234, 234,
            235, 235, 236, 236, 237, 237, 238, 238, 239, 239, 240, 240, 241, 241, 242, 242,
        },
};

static inline uint8_t grip_level(Side side, uint8_t level)
{
    return grip_levels[side][level];
}

void grips_enable_rumble(Side side, bool enabled)
{
    if (side < SIDES)
        grips.rumble[side] = enabled;
}

void grips_init(void)
{
    grips.level[LEFT] = 0;
    grips.level[RIGHT] = 0;
}

void grips_set_levels(uint8_t left, uint8_t right)
{
    grips.level[LEFT] = left;
    grips.level[RIGHT] = right;
    drive_grips(left, right);
}

RAM_CODE void grips_update(const uint8_t rumble[SIDES], bool feedback, bool locked,
                           uint8_t out[SIDES][STEP_SAMPLES])
{
    uint8_t drive[SIDES];
    for (Side side = LEFT; side < SIDES; ++side) {
        uint8_t own = grips.level[side];
        bool direct = feedback && !locked && grips.rumble[side];
        /* A side that neither has a level of its own nor takes the rumble is
         * driven with that level, which is 0. */
        drive[side] = !own && direct ? grip_level(side, rumble[side]) : own;

        /* Report the requested levels even when feedback is locked. */
        uint8_t asked = own ? own : grips.rumble[side] ? rumble[side] : SAMPLE_CENTER;
        memset(out[side], asked, STEP_SAMPLES);
    }
    drive_grips(drive[LEFT], drive[RIGHT]);
}

void grips_silence(void)
{
    grips.level[RIGHT] = 0;
    grips.level[LEFT] = 0;
    drive_grips(0, 0);
}
