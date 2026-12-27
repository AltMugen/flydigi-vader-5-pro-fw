#ifndef F5_PARSE_H
#define F5_PARSE_H
#include "radio.h"

enum { MAX_OUTPUT_LENGTH = 39 };

extern PacketCounts tx_rx_counts;

int parse_frame(RxSlot *rx);
void prepare_reply(const u8 *p, u8 n);
void short_reply(void);
/* With interrupts disabled, discard a prepared motor reply even after its metadata was retired. */
void discard_reply_command(u8 command);

#endif
