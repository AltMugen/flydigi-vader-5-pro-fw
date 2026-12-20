#ifndef MAIN_CLOCK_SETUP_H
#define MAIN_CLOCK_SETUP_H

/* Switch the system clock to 144 MHz from the crystal. SystemInit, the first
 * step, is declared by the peripheral library and called from reset.S. */
void configure_clocks(void);

#endif
