#ifndef MAIN_ACTIONS_H
#define MAIN_ACTIONS_H

#include "status.h"

typedef int Check(const DeviceStatus *status);
typedef void Notify(const DeviceStatus *status);

/* A state that has nothing to do at a step has no function for it. */
Check prepare_boot;
Check start_boot, start_factory, start_run, start_io;
Notify leave_run, leave_io;
Notify finish_boot, finish_factory, finish_sequence, finish_sleep, finish_ready, finish_run;

#endif
