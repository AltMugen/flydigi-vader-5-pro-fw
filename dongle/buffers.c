/* USB report storage. The extent of the unused fields is provisional. */
#include "scheduler.h"

/* Report lengths and flags shared with the USB service loop. */
u8 ef_ready = 0, dirty_groups = 0, raw_size = 0;
u8 channel_samples = 0;
u8 last_host_status = 0;
u8 repeat_length = 0, special_packet_ready = 0;
volatile u8 sent_kind = REPLY_NONE;

u8 reserved_after_stats[36];
RepeatBuffer repeat_data;
OutputBuffer output_data;
u8 reserved_after_output_data[10];
