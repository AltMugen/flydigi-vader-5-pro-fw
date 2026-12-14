/* Input filter setting and raw EF buffer shared by the radio and USB paths. */
#include "scheduler.h"

u8 axis_filter_mode = 2;
u8 ef_data[40];
u8 reserved_after_ef[4];
