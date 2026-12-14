/* Raw EF input buffer shared by the receiver interrupt and USB service. */
#include "scheduler.h"

u8 ef_data[40];
u8 reserved_after_ef[4];
