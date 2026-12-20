#ifndef MAIN_STORAGE_SLEEP_H
#define MAIN_STORAGE_SLEEP_H

#include <stdbool.h>

/* What the next start is told about the sleep before it. It is kept in the
 * backup registers, which a loss of their power clears, and in flash. */

typedef enum {
    SAVED_NOTHING,
    SAVED_IDLE,
    SAVED_WAKE, /* taken once by consume_wake_flag(); flash never keeps it */
    SAVED_UNPLUGGED,
    SAVED_RESUME,
    SAVED_QUICK
} SavedSleep;

/* False when neither place holds a state; state is SAVED_NOTHING then. */
bool load_sleep_state(SavedSleep *state);
/* Whether either place took it. */
bool save_sleep_state(SavedSleep state);
/* Whether the registers hold SAVED_WAKE, which is then removed from them. */
bool consume_wake_flag(void);
void clear_sleep_state(void);

#endif
