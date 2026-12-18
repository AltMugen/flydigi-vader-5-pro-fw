#ifndef MAIN_SYSTEM_SLEEP_H
#define MAIN_SYSTEM_SLEEP_H

#include "input/inputs.h"

void init_sleep(void);
void reset_inactivity(void);
void reset_sleep_timer(void);
void activity_update(const Inputs *inputs);
void link_changed(uint8_t mode, uint8_t transport, uint8_t old_link, uint8_t new_link);
void cancel_disconnect(void);
void begin_sleep(uint8_t reason);
void inactivity_tick(void);
void disconnect_poll(void);
void request_sleep(void);
void poll_sleep_button(uint8_t held);
void remember_resume(void);

void check_boot_reason(uint8_t wake);
uint8_t take_resume_flag(void);
uint8_t take_quick_flag(void);
void resume_boot(uint8_t wake);
void boot_poll(void);

#endif
