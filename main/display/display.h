#ifndef MAIN_DISPLAY_H
#define MAIN_DISPLAY_H

#include "input/inputs.h"

enum {
    DISPLAY_OFF,
    DISPLAY_TRANSITION,
    DISPLAY_PROFILE,
    DISPLAY_IDLE,
    DISPLAY_DOCK,
    DISPLAY_CALIBRATION
};

/* The types take_display_event() hands out. */
enum { DISPLAY_EVENT_SHUTDOWN = 2 /* the board answered again after OUTPUT_SHUTDOWN */ };

void show_pairing(void);
void request_pairing_display(void);
uint8_t pairing_code(void);
uint8_t pairing_enabled(void);
uint8_t pairing_changes(void);
uint8_t pairing_repeats(void);
int check_wake_input(void);
int startup_indicator(void);
int display_event_pending(void);
int take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);
void lights_update(Inputs *inputs);
void select_output(uint8_t mode);
void set_display(uint8_t mode);
void force_display(uint8_t mode);
uint32_t start_display(uint8_t mode);
int display_ready(uint8_t mode, uint32_t before);
int send_animation(const void *data, uint16_t length);
int send_colors(const void *data, uint16_t length);

#endif
