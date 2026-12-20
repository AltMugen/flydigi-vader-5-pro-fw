#ifndef MAIN_POWER_H
#define MAIN_POWER_H

#include "input/inputs.h"

void power_init(void);
void power_update(Inputs *inputs);
void power_idle(void);
/* Shuts the outputs and the board down when the new PowerState is standby. */
void stop_controller(uint8_t power);
void power_normal(void);
void notify_mode_change(uint8_t mode);

uint8_t companion_powered(void);
uint8_t controller_inactive(void);

/* What command 0x1f and three button chords ask for. Both update modes end in
 * a restart: the radio's when its chip answers again, Main's when the loader
 * resets the controller or the sequence times out. */
enum { SERVICE_MAIN_UPDATE, SERVICE_RADIO_UPDATE, SERVICE_POWER_OFF, SERVICE_WAIT };

int request_service(uint8_t service);
void request_reboot(void);
void request_reboot_after(uint32_t ms);
void request_pairing_reboot(uint32_t ms);
uint8_t reboot_pending(void);
void request_power_off(void);
void request_sleep_update(void);
void process_power_requests(void);

int resume_pending(void);
void enable_pairing_pin(void);
void restart_pairing(void);
void restart_pairing_after(uint32_t ms);
void power_cut(void);
/* Silences the grip motors and gives the display board time to wake. */
void stop_effects(void);
void reboot_after(uint32_t ms);

#endif
