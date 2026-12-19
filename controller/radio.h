#ifndef F5_RADIO_H
#define F5_RADIO_H
#include <stddef.h>
#include "protocol.h"

/* B80 ESB places the timestamp, RSSI and CRC status at byte offsets
 * dma[0] - 4, dma[0] + 2 and dma[0] + 3 in the variable-length DMA record. */
typedef union {
    volatile u8 dma[64];
    Packet packet;
    PairPacket pairing;
} RxBuffer;
STATIC_ASSERT(rx_buffer_size, sizeof(RxBuffer) == 64);

/* How long the controller listens for a reply after each frame. */
enum { UNPAIRED_RX_WAIT_US = 350, PAIRED_RX_WAIT_US = 550 };

extern RxBuffer receive_buffer;
extern volatile u32 rx_window;
extern volatile u16 rx_window_timeouts;

void radio_init(void);
void radio_irq(void);
void send_frame(const void *src);

#endif
