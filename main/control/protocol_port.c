#include "protocol/protocol.h"
#include "control/sleep.h"

/* What protocol/protocol.h tells the rest of the firmware. */

void protocol_frame_received(void)
{
    reset_inactivity();
}
