/* Duplicate suppression and retry limits for radio commands. */
#include "scheduler.h"

u8 last_radio_report[REPORT_SIZE];
u8 reserved_after_report[72];

/* Indexed by the number of outstanding timed commands. */
const u8 retry_limit[PENDING_SLOTS + 1] = {0, MAX_ATTEMPTS, 15, 7, 4};
