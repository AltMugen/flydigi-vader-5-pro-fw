#ifndef F5_PACKET_H
#define F5_PACKET_H
#include <stddef.h>
#include "protocol.h"

enum { PACKETS_SENT, PACKETS_RECEIVED };

/* B80 ESB places the timestamp, RSSI and CRC status at byte offsets
 * dma[0] - 4, dma[0] + 2 and dma[0] + 3 in the variable-length DMA record. */
typedef union {
    volatile u8 dma[64];
    Packet packet;
    PairPacket pairing;
} RxBuffer;
STATIC_ASSERT(rx_buffer_size, sizeof(RxBuffer) == 64);
extern Packet tx;
#endif
