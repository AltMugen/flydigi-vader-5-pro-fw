#ifndef MAIN_INDICATION_H
#define MAIN_INDICATION_H

#include <stdint.h>

void update_animation(void);
void indication_init(void);
void indication_update(uint16_t elapsed);
void indicate_scan(void);
void indicate_pairing(void);
void indicate_disconnected(void);
void indicate_connected(void);
void post_link_ready(void);
void indicate_link(void);
void refresh_indication(void);
void indicate_after(uint16_t delay);
void indicate_now(void);
int transition_busy(void);
void indicate_calibration(uint8_t active);
void mute_output(uint8_t muted);
void override_indication(uint8_t mode);
void clear_indication(void);
void test_color(uint8_t color);

#endif
