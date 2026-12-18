/* Convert 8-bit rumble levels into frequency and amplitude ranges. */
#include "waveform.h"
#include <string.h>

#define TRIGGER_CURVE { \
    {  0,  25, 40.0f, 40.0f, 0.0f, 0.09f, 0, 0}, \
    { 26,  50, 40.0f, 40.0f, 0.09f, 0.14f, 0, 0}, \
    { 51,  75, 40.0f, 45.0f, 0.14f, 0.19f, 0, 0}, \
    { 76, 100, 50.0f, 55.0f, 0.19f, 0.24f, 0, 0}, \
    {101, 125, 55.0f, 60.0f, 0.24f, 0.28f, 0, 0}, \
    {126, 150, 60.0f, 65.0f, 0.28f, 0.3f, 0, 0}, \
    {151, 175, 65.0f, 70.0f, 0.3f, 0.3f, 0, 0}, \
    {176, 200, 70.0f, 75.0f, 0.3f, 0.32f, 0, 0}, \
    {201, 225, 75.0f, 80.0f, 0.32f, 0.32f, 0, 0}, \
    {226, 255, 80.0f, 80.0f, 0.32f, 0.32f, 0, 0}, \
}

static const RumbleBand lt_default[10] = TRIGGER_CURVE;
static const RumbleBand rt_default[10] = TRIGGER_CURVE;

static const RumbleBand high_band[10] = {
    {  0,   1, 9.5f, 9.5f, 0.0f, 0.01f, 0, 6},
    {  2,   3, 9.5f, 9.5f, 0.01f, 0.03f, 0, 6},
    {  4,  32, 10.5f, 10.5f, 0.02f, 0.15f, 0, 6},
    { 33,  64, 10.5f, 10.5f, 0.15f, 0.25f, 0, 6},
    { 65,  96, 10.5f, 10.5f, 0.25f, 0.35f, 0, 6},
    { 97, 128, 10.5f, 11.0f, 0.35f, 0.43f, 0, 5},
    {129, 160, 11.05f, 12.0f, 0.43f, 0.48f, 0, 5},
    {161, 192, 12.0f, 13.0f, 0.48f, 0.55f, 0, 5},
    {193, 224, 13.0f, 13.5f, 0.55f, 0.6f, 0, 5},
    {225, 255, 13.5f, 14.0f, 0.6f, 0.65f, 0, 5},
};

static const RumbleBand low_band[10] = {
    {  0,   1, 0.0f, 18.0f, 0.0f, 0.01f, 0, 4},
    {  2,   3, 19.0f, 20.0f, 0.01f, 0.04f, 0, 4},
    {  4,  32, 20.3f, 24.0f, 0.04f, 0.16f, 0, 4},
    { 33,  64, 24.3f, 28.0f, 0.16f, 0.3f, 0, 4},
    { 65,  96, 28.3f, 33.0f, 0.3f, 0.39f, 0, 4},
    { 97, 128, 33.3f, 38.0f, 0.39f, 0.46f, 0, 4},
    {129, 160, 38.3f, 40.0f, 0.46f, 0.54f, 0, 4},
    {161, 192, 40.0f, 45.0f, 0.54f, 0.58f, 0, 4},
    {193, 224, 45.0f, 48.0f, 0.58f, 0.58f, 0, 4},
    {225, 255, 48.0f, 55.0f, 0.58f, 0.58f, 0, 4},
};

int bands_ready;
RumbleBand lt_bands[10], rt_bands[10], left_bands[10], right_bands[10];
uint8_t lt_count, rt_count, left_count, right_count;

void reset_bands(void)
{
    memcpy(lt_bands, lt_default, sizeof lt_bands);
    memcpy(rt_bands, rt_default, sizeof rt_bands);
    memcpy(left_bands, high_band, sizeof left_bands);
    memcpy(right_bands, low_band, sizeof right_bands);
    lt_count = 10;
    rt_count = 10;
    left_count = 10;
    right_count = 10;
}

int bands_init(void)
{
    memset(lt_bands, 0, sizeof lt_bands);
    memset(rt_bands, 0, sizeof rt_bands);
    memset(left_bands, 0, sizeof left_bands);
    memset(right_bands, 0, sizeof right_bands);
    reset_bands();
    bands_ready = 1;
    return 0;
}

int16_t render_band(uint8_t channel, uint8_t level, uint32_t rate, uint32_t *phase)
{
    Wave wave;
    if (lookup_band(channel, level, &wave))
        return 0;
    return render_wave(wave.shape, wave.hz, wave.gain, rate, phase);
}
