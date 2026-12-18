#include <stdint.h>

typedef struct {
    uint8_t mode, connection;
} ModeState;

typedef int Check(ModeState *state);
typedef void Notify(ModeState *state);

typedef struct {
    Check *prepare;
    Check *start;
    Notify *leave;
    Notify *finish;
} Transition;

Check prepare_run;
Notify leave_boot;
Notify finish_run;
Check start_boot;
Check start_idle;
Check prepare_boot;
Notify leave_run;
Notify leave_ready;
Check prepare_ready;
Check start_run;
Check start_ready;
Check prepare_usb;
Check prepare_radio;
Check prepare_idle;
Check prepare_pair;
Check start_pair;
Check prepare_sleep;
Check start_sleep;
Notify leave_sleep;
Notify leave_pair;
Notify leave_idle;
Notify finish_sleep;
Notify leave_io;
Notify finish_idle;
Notify finish_boot;
Notify finish_pair;
Notify finish_ready;
Check start_io;

const Transition transitions[10] = {
    {0},
    {prepare_boot, start_boot, leave_boot, finish_boot},
    {prepare_idle, start_idle, leave_idle, finish_idle},
    {prepare_pair, start_pair, leave_pair, finish_pair},
    {prepare_sleep, start_sleep, leave_sleep, finish_sleep},
    {prepare_ready, start_ready, leave_ready, finish_ready},
    {prepare_run, start_run, leave_run, finish_run},
    {prepare_run, start_run, leave_run, finish_run},
    {prepare_usb, start_io, leave_io, finish_run},
    {prepare_radio, start_io, leave_io, finish_run},
};
