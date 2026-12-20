#ifndef MAIN_REBOOT_H
#define MAIN_REBOOT_H

#include <stdbool.h>
#include <stdint.h>

/* What is asked for now and done on a later pass, by
 * process_power_requests(): a restart, at once or after a delay, a power-off
 * once the replies have left, and a reload of the idle timer. */

void request_reboot(void);
void request_reboot_after(uint32_t ms);
/* A restart that sets the pins for pairing just before it happens. */
void request_pairing_reboot(uint32_t ms);
/* Sets the pins for pairing at once and restarts on the next pass. */
void restart_pairing(void);
bool reboot_pending(void);
void request_power_off(void);
void request_sleep_update(void);
void process_power_requests(void);

#endif
