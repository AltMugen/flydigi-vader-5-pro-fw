#ifndef MAIN_RESET_H
#define MAIN_RESET_H

typedef enum {
    RESET_PIN,
    RESET_POWER,
    RESET_SOFTWARE,
    RESET_IWDG,
    RESET_WWDG,
    RESET_WAKE,
    RESET_UNKNOWN
} ResetReason;

/* Says why the processor started and clears the flag it went by. */
ResetReason reset_reason(void);
void board_reset(void);

#endif
