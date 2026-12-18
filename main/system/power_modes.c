#include <stddef.h>
#include <stdint.h>

typedef struct {
    void (*prepare)(void);
    void (*enter)(void);
    void (*poll)(void);
    uint8_t active;
} PowerMode;

void enter_suspend(void);
void suspend_poll(void);
void select_low_power(void);
void select_wake(void);
void wake_poll(void);
void enter_shutdown(void);
void select_off(void);
void shutdown_poll(void);

const PowerMode power_modes[6] = {
    {0},
    {0},
    {NULL, enter_suspend, suspend_poll, 1},
    {NULL, select_low_power, NULL, 0},
    {NULL, select_wake, wake_poll, 1},
    {enter_shutdown, select_off, shutdown_poll, 1},
};
