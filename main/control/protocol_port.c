#include "protocol/protocol.h"
#include "control/sleep.h"
#include "protocol/command.h"
#include "protocol/control_claim.h"
#include "system/status.h"

/* SDL's periodic information/status queries and renewal of its existing
 * control lease are not player activity. Keep the claim itself working: the
 * actual dispatcher still takes every frame and renews the lease exactly as
 * before. Limit the idle change to a wireless dongle; the original policy
 * remains for other transports, actionable commands and all other frames. */
static bool passive_host_poll(const uint8_t *frame)
{
    const DeviceStatus *status = device_status();
    if (!on_dongle(status->mode) || status->transport != TRANSPORT_WIRELESS)
        return false;

    /* Do not parse every rumble or companion report again on this path. */
    if (frame[2] != CMD_DEVICE_INFO && frame[2] != CMD_PROTOCOL_VERSIONS &&
        frame[2] != CMD_GET_CONTROL && frame[2] != CMD_SET_CONTROL)
        return false;

    uint8_t command, size;
    const uint8_t *data;
    if (!parse_request(frame, &command, &data, &size))
        return false;

    switch (command) {
        case CMD_DEVICE_INFO:
        case CMD_PROTOCOL_VERSIONS:
        case CMD_GET_CONTROL:
            return size == 0;
        case CMD_SET_CONTROL:
            return control_is_renewal(data, size);
        default:
            return false;
    }
}

void protocol_frame_received(const uint8_t *frame)
{
    if (!passive_host_poll(frame))
        reset_inactivity();
}
