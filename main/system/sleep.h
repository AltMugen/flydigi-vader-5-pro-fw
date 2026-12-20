#ifndef MAIN_SYSTEM_SLEEP_H
#define MAIN_SYSTEM_SLEEP_H

#include "system/modes.h"
#include "input/inputs.h"
#include <stdbool.h>

/* When the controller goes to sleep: the idle timer, the lost link, the held
 * sleep button, and what the next start is told about it. */

void init_sleep(void);
void reset_inactivity(void);
void activity_update(const Inputs *inputs);
/* Takes the bytes of DeviceStatus as they are: a ConnectionMode, a Transport
 * and two LinkStatus values. The transport and the old link are 0xff until
 * the first link status has been seen. */
void link_changed(uint8_t mode, uint8_t transport, uint8_t old_link, uint8_t new_link);
void cancel_disconnect(void);
void begin_sleep(SleepReason reason);
void inactivity_tick(void);
void disconnect_poll(void);
void request_sleep(void);
void poll_sleep_button(bool held);
void remember_resume(void);

/* At boot, before anything else: reads and removes what the last sleep saved. */
void check_boot_reason(bool wake);
bool take_resume_flag(void);
bool take_quick_flag(void);
void resume_boot(bool wake);

#endif
