#ifndef MAIN_DISPLAY_H
#define MAIN_DISPLAY_H

#include <stdint.h>

enum { DISPLAY_OFF, DISPLAY_TRANSITION, DISPLAY_PROFILE, DISPLAY_IDLE, DISPLAY_DOCK,
       DISPLAY_CALIBRATION };

void show_pairing(void);
void select_output(uint8_t mode);
void set_display(uint8_t mode);
void force_display(uint8_t mode);
uint32_t start_display(uint8_t mode);
int display_ready(uint8_t mode, uint32_t sequence);
int send_animation(const void *data, uint16_t length);
int send_colors(const void *data, uint16_t length);

#endif
