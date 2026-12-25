#ifndef SI_LIGHTING_H
#define SI_LIGHTING_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { SI_LED_COUNT = 10, SI_LED_BYTES = 30, SI_LED_DMA_BYTES = 241,
       SI_ANIM_BYTES = 320, SI_ANIM_HEADER_SIZE = 20, SI_ANIM_BANKS = 22,
       SI_ANIM_KEYS = 10 };
typedef struct { uint8_t raw[SI_ANIM_BYTES]; } SiAnimation;
typedef enum { SI_ANIM_LOOP = 0, SI_ANIM_FINISH_CYCLE = 1, SI_ANIM_WAIT_PENDING = 2 } SiAnimationPhase;
typedef struct {
    SiAnimation bank[SI_ANIM_BANKS], active;
    uint8_t selected, pending, key, last_key, brightness, header_flag;
    uint16_t interval_ticks, phase_tick;
    bool pending_valid;
    uint32_t mode;
    SiAnimationPhase phase;
    uint8_t start_rgb[SI_LED_BYTES], end_rgb[SI_LED_BYTES], rendered_rgb[SI_LED_BYTES], grb[SI_LED_BYTES];
} SiLighting;
typedef enum { SI_LED_IDLE, SI_LED_FRAME, SI_LED_INVALID_KEY_RANGE } SiLightingResult;
typedef void (*SiLedSubmit)(void *context, const uint8_t grb[SI_LED_BYTES]);
void si_lighting_cold_init(SiLighting *s);
void si_animation_load_header(SiLighting *s);
void si_animation_select(SiLighting *s, uint8_t bank, uint32_t mode);
void si_animation_select_default(SiLighting *s, uint8_t bank);
bool si_animation_upload(SiLighting *s, const uint8_t *data, uint16_t size);
bool si_rgb_upload(SiLighting *s, const uint8_t *data, uint16_t size, SiLedSubmit submit, void *ctx);
uint8_t si_clamp_u8(int32_t value);
SiLightingResult si_animation_tick(SiLighting *s, uint8_t display_state, SiLedSubmit submit, void *ctx);
void si_led_encode(const uint8_t grb[SI_LED_BYTES], uint8_t out[SI_LED_DMA_BYTES]);
#endif
