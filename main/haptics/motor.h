#ifndef MAIN_HAPTICS_MOTOR_H
#define MAIN_HAPTICS_MOTOR_H

#include <stdint.h>

typedef struct {
    uint8_t type, press, release, sustained, gap;
    uint8_t gain, start_gain, end_gain, effect, release_effect;
    uint16_t length;
    uint8_t samples[800];
} TriggerProgram;

void motor_init(void);
void motor_update(uint16_t elapsed);
void stop_effects(void);
void trigger_motor_init(void);
void load_trigger_program(uint8_t side, const TriggerProgram *program);
void trigger_reset(uint8_t side);
void write_trigger_samples(const uint8_t *left, const uint8_t *right, uint32_t count);
void set_grip_mode(uint8_t side, uint8_t mode);
void grip_motor_init(void);
void update_triggers(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt,
                     uint8_t *lt_out, uint8_t *rt_out);
void update_grips(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt,
                  uint8_t feedback, uint8_t locked, uint8_t *left_out, uint8_t *right_out);
void set_grip_levels(uint8_t left, uint8_t right);
void write_grip_samples(const uint8_t *left, const uint8_t *right, uint32_t count);
void silence_grips(void);

int bands_init(void);
void effects_init(void);
void rumble_init(void);
void ranges_init(void);
void configure_trigger_wave(uint8_t side, uint8_t mode, uint8_t level, uint8_t threshold);
void configure_grip_wave(uint8_t side, uint8_t mode, uint8_t level);
void render_rumble(uint8_t mask, uint8_t left, uint8_t right, uint8_t lt, uint8_t rt,
                   uint8_t *lt_out, uint8_t *rt_out, uint8_t *left_out, uint8_t *right_out);
uint8_t trigger_duty(uint8_t side, uint8_t left, uint8_t right, uint8_t value, uint8_t threshold);
uint8_t filter_duty(uint8_t side, uint8_t duty);
int select_effect(uint8_t side, uint8_t type, uint8_t x, uint8_t y, uint8_t press);
void load_effect(uint8_t side, const TriggerProgram *program);
uint8_t trigger_engaged(uint8_t side, uint8_t value);
void reset_effect(uint8_t side);
uint8_t render_effect(uint8_t lt, uint8_t rt, uint8_t *lt_out, uint8_t *rt_out,
                      uint8_t *left_out, uint8_t *right_out);
typedef struct {
    uint32_t sample_rate;
    uint16_t length;
} ToneConfig;

extern const ToneConfig tone_config;
int tone_init(const ToneConfig *config);
int tone_status(void);

#endif
