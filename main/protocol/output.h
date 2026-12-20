#ifndef MAIN_OUTPUT_H
#define MAIN_OUTPUT_H

#include <stdint.h>

/* What select_output() in display/ sets the display board up for. */
typedef enum {
    OUTPUT_OFF,
    OUTPUT_BLUETOOTH,       /* CONNECTION_BLUETOOTH over the air */
    OUTPUT_BLUETOOTH_ALIAS, /* CONNECTION_BLUETOOTH_ALIAS over the air */
    OUTPUT_SWITCH,
    OUTPUT_FLASHPLAY,
    OUTPUT_WIRED,   /* the dongle modes, the cable and the factory test */
    OUTPUT_SHUTDOWN /* what the power-off sequence selects */
} OutputMode;

void set_output(uint8_t left, uint8_t right);
void clear_output(void);
uint8_t third_party_active(void);
uint8_t dinput_due(void);
void revoke_control(void);
void control_tick(void);
uint8_t control_notice(uint8_t *reply);
void apply_rumble(const uint8_t *frame);

#endif
