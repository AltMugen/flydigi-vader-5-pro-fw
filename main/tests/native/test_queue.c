/* The packet queue between the serial port and the protocol: its bounds, its
 * order and what it turns down. */
#include "protocol/queue.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

enum { WIDE_CAPACITY = 8, WIDE_STRIDE = sizeof(Packet) + 4, GUARD = 0xa5 };

static Packet slots[QUEUE_SIZE];

static PacketQueue empty_queue(void)
{
    memset(slots, 0, sizeof slots);
    return (PacketQueue){sizeof(Packet), QUEUE_SIZE, 0, 0, (uint8_t *)slots};
}

/* A packet that can be told from every other one of the last 256. */
static void fill(uint8_t *data, unsigned size, unsigned number)
{
    for (unsigned i = 0; i < size; ++i)
        data[i] = number + i * 3;
}

static QueueStatus push(PacketQueue *queue, unsigned size, unsigned number)
{
    uint8_t data[PACKET_CAPACITY];
    fill(data, size, number);
    return queue_push(queue, data, size);
}

static void expect_next(const PacketQueue *queue, unsigned size, unsigned number)
{
    uint8_t data[PACKET_CAPACITY];
    fill(data, size, number);
    const Packet *packet = queue_peek(queue);
    assert(packet && packet->size == size && !memcmp(packet->data, data, size));
}

static void check_empty(void)
{
    PacketQueue queue = empty_queue();
    assert(queue_count(&queue) == 0 && !queue_peek(&queue));

    /* There is nothing to remove, and trying does not upset what follows. */
    queue_pop(&queue);
    assert(queue_count(&queue) == 0 && !queue_peek(&queue));
    assert(push(&queue, 10, 1) == QUEUE_OK);
    assert(queue_count(&queue) == 1);
    expect_next(&queue, 10, 1);

    /* Looking at a packet leaves it there. */
    expect_next(&queue, 10, 1);
    assert(queue_count(&queue) == 1);
    queue_pop(&queue);
    assert(queue_count(&queue) == 0 && !queue_peek(&queue));
    puts("An empty queue passed");
}

static void check_full(void)
{
    PacketQueue queue = empty_queue();
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) {
        assert(queue_count(&queue) == i);
        assert(push(&queue, 20 + i, i) == QUEUE_OK);
    }
    assert(queue_count(&queue) == QUEUE_SIZE);

    /* The packet that does not fit is lost. Those already held are not. */
    Packet before[QUEUE_SIZE];
    memcpy(before, slots, sizeof before);
    assert(push(&queue, 30, 99) == QUEUE_FULL);
    assert(queue_count(&queue) == QUEUE_SIZE && !memcmp(before, slots, sizeof before));

    /* One removal makes room for exactly one more, which comes out last. */
    expect_next(&queue, 20, 0);
    queue_pop(&queue);
    assert(push(&queue, 30, 50) == QUEUE_OK && push(&queue, 30, 51) == QUEUE_FULL);
    for (unsigned i = 1; i < QUEUE_SIZE; ++i) {
        expect_next(&queue, 20 + i, i);
        queue_pop(&queue);
    }
    expect_next(&queue, 30, 50);
    queue_pop(&queue);
    assert(!queue_peek(&queue));
    puts("A full queue passed");
}

static void check_sizes(void)
{
    PacketQueue queue = empty_queue();
    assert(push(&queue, 0, 0) == QUEUE_OK);
    assert(push(&queue, 1, 1) == QUEUE_OK);
    assert(push(&queue, PACKET_CAPACITY, 2) == QUEUE_OK);

    /* 256 and 261 would pass for 0 and 5 in a byte. */
    static const uint32_t too_long[] = {PACKET_CAPACITY + 1, 255, 256, 261, 65536, UINT32_MAX};
    static const uint8_t data[300];
    Packet before[QUEUE_SIZE];
    memcpy(before, slots, sizeof before);
    for (unsigned i = 0; i < sizeof too_long / sizeof *too_long; ++i) {
        assert(queue_push(&queue, data, too_long[i]) == QUEUE_TOO_LONG);
        assert(queue_count(&queue) == 3 && !memcmp(before, slots, sizeof before));
    }

    expect_next(&queue, 0, 0);
    queue_pop(&queue);
    expect_next(&queue, 1, 1);
    queue_pop(&queue);
    expect_next(&queue, PACKET_CAPACITY, 2);
    queue_pop(&queue);
    assert(!queue_count(&queue));
    puts("Packet sizes passed");
}

/* Runs far enough for both counters to pass 256 several times, with every
 * depth from empty to full on the way. The slots are wider than a packet. */
static void check_wrap(void)
{
    static uint8_t buffer[WIDE_CAPACITY * WIDE_STRIDE];
    memset(buffer, GUARD, sizeof buffer);
    PacketQueue queue = {WIDE_STRIDE, WIDE_CAPACITY, 0, 0, buffer};
    unsigned pushed = 0, popped = 0;
    for (unsigned round = 0; round < 400; ++round) {
        /* At times more than fits, so that the queue is also met full. */
        for (unsigned n = round % (WIDE_CAPACITY + 2); n; --n) {
            bool room = pushed - popped < WIDE_CAPACITY;
            assert(push(&queue, pushed % (PACKET_CAPACITY + 1), pushed) ==
                   (room ? QUEUE_OK : QUEUE_FULL));
            pushed += room;
            assert(queue_count(&queue) == pushed - popped);
        }
        for (unsigned n = round * 5 % (WIDE_CAPACITY + 1); n; --n) {
            if (popped == pushed) {
                assert(!queue_peek(&queue));
            } else {
                expect_next(&queue, popped % (PACKET_CAPACITY + 1), popped);
                ++popped;
            }
            queue_pop(&queue);
            assert(queue_count(&queue) == pushed - popped);
        }
    }
    assert(popped > 3 * 256);

    /* Nothing was written between the packets. */
    for (unsigned i = 0; i < WIDE_CAPACITY; ++i) {
        for (unsigned j = sizeof(Packet); j < WIDE_STRIDE; ++j)
            assert(buffer[i * WIDE_STRIDE + j] == GUARD);
    }
    puts("Order and counts over the wrap of the counters passed");
}

int main(void)
{
    check_empty();
    check_full();
    check_sizes();
    check_wrap();
    return 0;
}
