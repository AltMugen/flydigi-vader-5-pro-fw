#ifndef MAIN_DISPLAY_H
#define MAIN_DISPLAY_H

#include "system/status.h"
#include <stdbool.h>
#include <stdint.h>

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
int display_event_pending(void);
int take_display_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);
void select_output(uint8_t mode);
void set_display(uint8_t mode);
void force_display(uint8_t mode);
uint32_t start_display(uint8_t mode);
int display_ready(uint8_t mode, uint32_t before);

/* For the other files of display/. */
void handle_pairing_code(uint8_t code);
bool service_pairing(void);
void poll_shutdown(void);
uint8_t display_output_mode(void);
uint8_t display_transport(const DeviceStatus *s);
uint8_t board_indicator(void);
/* Sends the display to the board when it changed, or in any case if forced. */
void update_display(uint8_t force);
/* Makes the next update_display() send the display again. */
void display_invalidate(void);

#endif
