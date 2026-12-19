#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include "input/inputs.h"

void power_init(void);
void power_update(Inputs *inputs);
void power_idle(void);
void stop_controller(uint8_t low);
void power_normal(void);
void notify_mode_change(uint8_t mode, uint8_t previous, uint8_t current);

void companion_power_init(void);
uint8_t companion_powered(void);
uint8_t charging_inactive(const Inputs *inputs);
void watch_power_input(const Inputs *inputs);

int request_test(uint8_t test);
void request_reboot(void);
void request_reboot_after(uint32_t ms);
void request_pairing_reboot(uint32_t ms);
uint8_t reboot_pending(void);
void request_power_off(void);
void request_sleep_update(void);
void process_power_requests(void);

int resume_pending(void);
uint8_t power_interlock(void);
void release_interlock(uint8_t power, uint8_t link);
void enable_pairing_pin(void);
void restart_pairing(void);
void restart_pairing_after(uint32_t ms);
void power_cut(void);
void reboot_after(uint32_t ms);

#endif
