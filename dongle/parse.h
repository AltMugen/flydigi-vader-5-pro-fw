#ifndef F5_PARSE_H
#define F5_PARSE_H
#include "radio.h"

enum { MAX_OUTPUT_LENGTH = 39 };

extern PacketCounts tx_rx_counts;

int parse_frame(RxSlot *rx);
void prepare_reply(u8 *p, u8 n);
void short_reply(void);

#endif
