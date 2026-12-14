#ifndef F5_PACKET_H
#define F5_PACKET_H
#include <stddef.h>
#include <stdint.h>
#include "platform.h"

/* Layout shared between transmit, receive and the initial RAM image.
 * TC32 uses little-endian packed fields. The peer field begins at byte 6. */
typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    u8 body[34];
} Packet;

typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    u32 peer;
    u32 token;
} PairPacket;

typedef char check_pair_token[offsetof(PairPacket, token) == 10 ? 1 : -1];
extern Packet tx;
/* Form the address from the packet base to preserve the shared TC32 relocation. */
#define TX_BODY ((u8 *)((uintptr_t)&tx + offsetof(Packet, body)))
extern PairPacket pair_packet;
#endif
