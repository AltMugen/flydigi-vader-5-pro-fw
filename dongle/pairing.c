/* Controller identification during pairing. */
#include <string.h>
#include "receiver.h"

u16 startup_delay = STARTUP_TICKS;
u32 pairing_access_code = DEFAULT_PAIR_ID;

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
