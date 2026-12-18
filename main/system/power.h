#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include <stdint.h>

int request_test(uint8_t test);
void request_reboot(void);
uint8_t reboot_pending(void);
void request_power_off(void);
void request_sleep_update(void);
void process_power_requests(void);

int resume_pending(void);
void restart_pairing(void);
void restart_pairing_after(uint32_t ms);
void power_cut(void);
void reboot_after(uint32_t ms);

#endif
