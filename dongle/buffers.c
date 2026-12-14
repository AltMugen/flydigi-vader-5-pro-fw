/* USB report storage. The extent of the unused fields is provisional. */
#include "scheduler.h"

u8 reserved_after_stats[36];
u8 repeat_data[20];
u8 output_data[40];
u8 reserved_after_output_data[10];
