#ifndef MAIN_ACTIONS_H
#define MAIN_ACTIONS_H

#include "status.h"

typedef int Check(DeviceStatus *status);
typedef void Notify(DeviceStatus *status);

Check prepare_boot, prepare_idle, prepare_pair, prepare_sleep;
Check prepare_ready, prepare_run, prepare_usb, prepare_radio;
Check start_boot, start_idle, start_pair, start_sleep, start_ready, start_run, start_io;
Notify leave_boot, leave_idle, leave_pair, leave_sleep, leave_ready, leave_run, leave_io;
Notify finish_boot, finish_idle, finish_pair, finish_sleep, finish_ready, finish_run;

#endif
