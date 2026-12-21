#ifndef MAIN_BOOT_H
#define MAIN_BOOT_H

#include <stdbool.h>
#include <stdint.h>

/* Why the controller is starting. */
typedef enum {
    BOOT_COLD,   /* power, a reset, or a sleep that saved nothing to act on */
    BOOT_WAKE,   /* the wake flag was set in the backup register */
    BOOT_RESUME, /* out of a sleep that asked to come back into standby */
    BOOT_QUICK   /* start at once: no settling time, no look at the indicator */
} BootReason;

/* The steps wait_for_startup() goes through, one per boot_step(). */
typedef enum {
    BOOT_STEP_INPUT,  /* wait for the display board's startup indicator */
    BOOT_STEP_WAKE,   /* a press during a resume turns it into a quick start */
    BOOT_STEP_STATUS, /* read the device status */
    BOOT_STEP_ENTER,  /* enter the first state */
    BOOT_STEP_DONE
} BootStep;

/* What boot.c keeps. It is declared here for the tests, which set the
 * reason; nothing else reads it. */
typedef struct {
    BootReason reason;   /* set by board_init(); BOOT_STEP_WAKE may make it BOOT_QUICK */
    bool pending_resume; /* the resume still stands, so the first state is standby */
    uint8_t attempts;    /* looks at the startup indicator so far */
    BootStep step;
} BootState;

void board_init(void);
void devices_init(void);
void services_init(void);
void boot_step(void);
void wait_for_startup(void);

#endif
