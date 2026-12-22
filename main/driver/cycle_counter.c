/* The core's cycle counter, or microseconds from the 1 kHz timer on a chip
 * without one. The MH2113 has the counter: the one controller tried counts in
 * cycles. The architecture leaves it optional, so start-up still checks. */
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
    /* Rounds of a wait in which the counter has to move, by at least one
     * cycle and at most MAX_LOOP_CYCLES cycles a round. */
    SETTLE_LOOPS = 64,
    MAX_LOOP_CYCLES = 64,
};

static CountUnit unit;

static int cycles_run(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    if (DWT_CTRL & DWT_NOCYCCNT)
        return 0;
    DWT_CYCCNT = 0;
    DWT_CTRL |= DWT_CYCCNTENA;
    uint32_t first = DWT_CYCCNT;
    for (volatile int i = 0; i < SETTLE_LOOPS; ++i)
        ;
    uint32_t moved = DWT_CYCCNT - first;
    /* An access whose fault was ignored reads as anything, so only a count
     * that starts near zero and moves by about the wait is the counter. */
    return (DWT_CTRL & DWT_CYCCNTENA) && first < SETTLE_LOOPS && moved >= SETTLE_LOOPS &&
           moved <= SETTLE_LOOPS * MAX_LOOP_CYCLES;
}

/* A chip without the unit may answer its addresses with a bus fault, which
 * at start-up would leave nothing but a debug probe to bring it back. The
 * probe runs with faults masked and told to ignore bus faults, so that such
 * an access goes by instead. */
static int cycles_run_safely(void)
{
    __disable_fault_irq();
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    int run = cycles_run();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    __enable_fault_irq();
    return run;
}

CountUnit cycle_counter_init(void)
{
    unit = cycles_run_safely() ? COUNT_CYCLES : COUNT_MICROSECONDS;
    return unit;
}

uint32_t cycle_counter_read(void)
{
    return unit == COUNT_CYCLES ? DWT_CYCCNT : timebase_microseconds();
}
