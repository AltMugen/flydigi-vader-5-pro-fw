/* The core's cycle counter, or microseconds from the 1 kHz timer on a chip
 * without one. Whether the MH2113 has the counter is not known, so the first
 * read decides. */
#include "driver/cycle_counter.h"
#include "driver/timebase.h"
#include <stm32f10x.h>

/* The data watchpoint and trace unit, which keeps the cycle counter. The
 * CMSIS headers here name the debug registers but not this unit's. */
#define DWT_CTRL   (*(volatile uint32_t *)0xe0001000u)
#define DWT_CYCCNT (*(volatile uint32_t *)0xe0001004u)

enum {
    DWT_CYCCNTENA = 1u << 0,
    DWT_NOCYCCNT = 1u << 25, /* set where the unit has no cycle counter */
    /* Cycles to wait before looking whether the counter moved. */
    SETTLE_LOOPS = 64,
};

static CountUnit unit;

static int cycles_run(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    if (DWT_CTRL & DWT_NOCYCCNT)
        return 0;
    DWT_CYCCNT = 0;
    DWT_CTRL |= DWT_CYCCNTENA;
    for (volatile int i = 0; i < SETTLE_LOOPS; ++i)
        ;
    return DWT_CYCCNT != 0;
}

CountUnit cycle_counter_init(void)
{
    unit = cycles_run() ? COUNT_CYCLES : COUNT_MICROSECONDS;
    return unit;
}

uint32_t cycle_counter_read(void)
{
    return unit == COUNT_CYCLES ? DWT_CYCCNT : timebase_microseconds();
}
