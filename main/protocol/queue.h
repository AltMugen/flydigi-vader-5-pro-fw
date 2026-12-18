#ifndef MAIN_QUEUE_H
#define MAIN_QUEUE_H

#include <stdint.h>

enum { PACKET_CAPACITY = 38, QUEUE_SIZE = 4 };

typedef struct {
    uint8_t size;
    uint8_t offset;
    uint8_t data[PACKET_CAPACITY];
} Packet;

typedef struct {
    uint32_t stride;
    uint16_t capacity;
    uint8_t write, read;
    uint8_t *buffer;
} PacketQueue;

extern PacketQueue rx_queue, priority_queue, tx_queue;

void reset_queues(void);
uint8_t queue_count(const PacketQueue *queue);
int queue_push(PacketQueue *queue, const void *data, uint32_t size);
Packet *queue_peek(const PacketQueue *queue);
void queue_pop(PacketQueue *queue);

#endif
