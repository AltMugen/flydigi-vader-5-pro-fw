#ifndef F5_PACKET_H
#define F5_PACKET_H
#include <stddef.h>
#include "protocol.h"

enum { PACKETS_SENT, PACKETS_RECEIVED };

/* radio_length counts kind and the body. A data frame ends with two bytes
 * after the report, or directly after RF_SYNC during synchronization.
 * The controller echoes the receiver sequence in the penultimate byte. */
typedef struct {
    u32 dma_length;
    u8 radio_length, kind;
    union {
        u8 body[REPORT_SIZE + RF_TRAILER_SIZE];
        struct {
            Report report;
            u8 sequence, hop_status;
        };
    };
} Packet;

/* B80 ESB places the timestamp, RSSI and CRC status at byte offsets
 * dma[0] - 4, dma[0] + 2 and dma[0] + 3 in the variable-length DMA record. */
typedef union {
    volatile u8 dma[64];
    Packet packet;
    PairPacket pairing;
} RxBuffer;
STATIC_ASSERT(rx_buffer_size, sizeof(RxBuffer) == 64);
STATIC_ASSERT(packet_size, sizeof(Packet) == 40);
STATIC_ASSERT(packet_sequence, offsetof(Packet, sequence) == 38);
STATIC_ASSERT(packet_hop_status, offsetof(Packet, hop_status) == 39);
extern Packet tx;
#endif
