#ifndef F5_CHANNELS_H
#define F5_CHANNELS_H
#include "hopping.h"

/* Channel changes take effect after the receiver acknowledges the request. */
typedef enum {
    HOP_IDLE = 0,
    HOP_MONITOR = 1,
    HOP_REQUEST = 2,
    HOP_COOLDOWN = 3,
    HOP_START_DELAY = 16,
    HOP_SYNC = 17
} HopState;
STATIC_ASSERT(hop_state_size, sizeof(HopState) == 1);

/* Slots 0, 3 and 6 never participate in channel rotation. */
#define IS_FIXED_HOP(i) ((i) == 0 || (i) == 3 || (i) == 6)

extern HopState hop_state;
extern u8 target_channel_index, rf_hop_position, rf_hop_phase, hop_holdoff;
extern u16 current_misses[CHANNEL_COUNT];

u8 status_byte(void);
void link_ack(const u8 *p);
void score_channels(void);
void drop_link(void);

#endif
