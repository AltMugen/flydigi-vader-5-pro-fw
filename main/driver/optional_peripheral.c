#include "driver/optional_peripheral.h"

/* Hooks for an optional peripheral, stubbed out in this build. The callers
 * were recovered from the factory image and are kept as they are: the
 * indication code posts numbered notices and the dock's colours to it, and
 * the host's snapshot command reports its status. What the peripheral was is
 * not known. The stubs give each caller the answer of a part that is absent
 * or has nothing to say, and none of them reaches hardware. They stay because
 * the host can reach them through the snapshot and the indication commands. */

/* Takes a numbered notice (scan, pairing, connected...) and reports it sent. */
bool send_indication(uint8_t code)
{
    return true;
}

/* Offers the colours to show; they are not read. */
bool indication_available(const void *frame)
{
    return true;
}

/* Byte 10 of the host's snapshot. */
uint8_t peripheral_status(void)
{
    return 0;
}
