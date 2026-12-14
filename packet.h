#ifndef F5_PACKET_H
#define F5_PACKET_H
#include <stddef.h>
#include <stdint.h>
#include "platform.h"

/* Layout shared between transmit, receive and the initial RAM image.
 * TC32 uses little-endian packed fields. Only the DMA object itself is aligned. */
typedef union __attribute__((aligned(4))) {
    u32 raw;
    u16 halves[2];
} UnitId;

typedef struct __attribute__((aligned(4))) {
    u32 dma_length;
    u8 radio_length, kind;
    u8 body[34];
} Packet;

typedef struct __attribute__((packed)) {
    u32 dma_length;
    u8 radio_length, kind;

    union {
        u32 raw;
        u16 halves[2];
    } peer;

    u32 token;
} PairFields;

typedef union __attribute__((aligned(4))) {
    PairFields fields;
    u8 raw[16];
} PairPacket;

typedef char check_pair_token[offsetof(PairFields, token) == 10 ? 1 : -1];
extern UnitId unit_id;
extern Packet tx;
/* Form the address from the packet base to preserve the shared TC32 relocation. */
#define TX_BODY ((u8 *)((uintptr_t)&tx + offsetof(Packet, body)))
extern PairPacket pairing;
#endif
