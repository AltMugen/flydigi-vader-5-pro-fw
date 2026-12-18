#include "queue.h"

enum { CAPACITY = 4 };

static Packet tx_buffer[CAPACITY];
static Packet priority_buffer[CAPACITY];
static Packet rx_buffer[CAPACITY];

PacketQueue tx_queue = {sizeof(Packet), CAPACITY, 0, 0, (uint8_t *)tx_buffer};
PacketQueue priority_queue = {sizeof(Packet), CAPACITY, 0, 0, (uint8_t *)priority_buffer};
PacketQueue rx_queue = {sizeof(Packet), CAPACITY, 0, 0, (uint8_t *)rx_buffer};

void reset_queues(void)
{
    tx_queue.write = tx_queue.read = 0;
    priority_queue.write = priority_queue.read = 0;
    rx_queue.write = rx_queue.read = 0;
}
