#ifndef MAIN_ACTIONS_H
#define MAIN_ACTIONS_H

#include "status.h"

/* The steps of a change of state, see transitions.c. A state that has
 * nothing to do at a step has no function for it. A prepare or start step
 * returns 0 to refuse the change. */
int prepare_boot(const DeviceStatus *s);
int start_boot(const DeviceStatus *s);
int start_factory(const DeviceStatus *s);
int start_run(const DeviceStatus *s);
int start_io(const DeviceStatus *s);
void leave_run(const DeviceStatus *s);
void leave_io(const DeviceStatus *s);
void finish_boot(const DeviceStatus *s);
void finish_factory(const DeviceStatus *s);
void finish_sequence(const DeviceStatus *s);
void finish_sleep(const DeviceStatus *s);
void finish_ready(const DeviceStatus *s);
void finish_run(const DeviceStatus *s);

#endif
