#ifndef F5_PACKET_H
#define F5_PACKET_H
#include <stddef.h>
#include "protocol.h"

enum { PACKETS_SENT, PACKETS_RECEIVED };

/* Layout shared between transmit, receive and the initial RAM image.
 * TC32 uses little-endian packed fields. The peer field begins at byte 6. */
typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    union {
        u8 body[REPORT_SIZE + 2];
        Report report;
    };
} Packet;

typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    u32 peer;
    u32 token;
} PairPacket;

/* The receive DMA writes the packet and radio status into the same buffer. */
typedef union {
    u8 bytes[64];
    Packet packet;
    PairPacket pairing;
    volatile u8 dma_length;
} RxBuffer;
STATIC_ASSERT(rx_buffer_size, sizeof(RxBuffer) == 64);
STATIC_ASSERT(packet_size, sizeof(Packet) == 40);
STATIC_ASSERT(pair_token, offsetof(PairPacket, token) == 10);
extern Packet tx;
extern PairPacket pair_packet;
#endif
