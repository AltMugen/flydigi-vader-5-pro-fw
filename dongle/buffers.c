/* USB report storage. The extent of the unused fields is provisional. */
#include "scheduler.h"

u8 reserved_after_stats[36];
RepeatBuffer repeat_data;
OutputBuffer output_data;
u8 reserved_after_output_data[10];
