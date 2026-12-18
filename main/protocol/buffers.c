#include "queue.h"

static Packet tx_buffer[QUEUE_SIZE];
static Packet priority_buffer[QUEUE_SIZE];
static Packet rx_buffer[QUEUE_SIZE];

PacketQueue tx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)tx_buffer};
PacketQueue priority_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)priority_buffer};
PacketQueue rx_queue = {sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)rx_buffer};

void reset_queues(void)
{
    tx_queue.write = tx_queue.read = 0;
    priority_queue.write = priority_queue.read = 0;
    rx_queue.write = rx_queue.read = 0;
}
