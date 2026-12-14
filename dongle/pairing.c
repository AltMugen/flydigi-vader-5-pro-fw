/* Controller identification during pairing. */
#include <string.h>
#include "receiver.h"

u16 startup_delay = STARTUP_TICKS;
u32 pairing_access_code = DEFAULT_PAIR_ID;

int (*pair_callback)(const PairPacket *) = 0;
u16 sent_total = 0;
u8 alternate = 0, last_rx_rssi = 0;
u16 slow_ticks = 0, ota_word = 0;

int check_id(const PairPacket *request)
{
    u8 id[16] = {0};
    memcpy(id, &request->controller_token, sizeof last_id);
    if (!memcmp(&last_id, id, sizeof last_id))
        pair_state = 1;
    else
        memcpy(&last_id, id, sizeof last_id);
    return 1;
}
