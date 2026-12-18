#include "commands.h"
#include "stats.h"
#include "stream.h"
#include "driver/motors.h"

void timed_motor(const uint8_t *data)
{
    uint8_t flags = data[0];
    if (((flags >> 2) | (flags >> 3) | (flags >> 4)) & 1) {
        count_motor_packet(1);
        stream_motor_packet(data);
    } else {
        count_motor_packet(0);
    }
}

uint8_t motor_playing(void)
{
    return motors_busy();
}
