#ifndef F5_RADIO_H
#define F5_RADIO_H
#include "protocol.h"

enum {
    TIMER_COUNTS_PER_US = SYSTEM_CLOCK_HZ / 1000000,
    TIMER_COUNTS_PER_MS = SYSTEM_CLOCK_HZ / 1000
};

/* Each DMA slot includes the received frame and B80 status bytes. */
enum { RX_SLOT_COUNT = 2, RX_SLOT_BYTES = 80 };

typedef union {
    u8 dma[RX_SLOT_BYTES];
    Packet packet;
    PairPacket pairing;
} RxSlot;
STATIC_ASSERT(rx_slot_size, sizeof(RxSlot) == RX_SLOT_BYTES);

/* Replies share a single TX buffer across pairing and data frames. */
typedef struct {
    u32 dma_length;
    u8 length, type, payload[58];
} Response;
STATIC_ASSERT(response_layout, sizeof(Response) == 64 && offsetof(Response, payload) == 6);

extern RxSlot slots[RX_SLOT_COUNT];
extern RxSlot *volatile frame;
extern Response response;
extern TxPhase phase;

void setup_radio(void);
void listen(void);
void start_response(int length);
void tx_done(void);
void rx_done(void);

#endif
