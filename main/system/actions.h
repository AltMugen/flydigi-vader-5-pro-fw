#ifndef MAIN_ACTIONS_H
#define MAIN_ACTIONS_H

#include "status.h"

typedef int Check(const DeviceStatus *status);
typedef void Notify(const DeviceStatus *status);

Check prepare_boot, prepare_factory, prepare_sequence, prepare_sleep;
Check prepare_ready, prepare_run, prepare_companion, prepare_raw;
Check start_boot, start_factory, start_sequence, start_sleep, start_ready, start_run, start_io;
Notify leave_boot, leave_factory, leave_sequence, leave_sleep, leave_ready, leave_run, leave_io;
Notify finish_boot, finish_factory, finish_sequence, finish_sleep, finish_ready, finish_run;

#endif
