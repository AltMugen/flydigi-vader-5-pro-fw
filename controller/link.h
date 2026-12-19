#ifndef F5_LINK_H
#define F5_LINK_H
#include "protocol.h"

/* Pairing, the transmit cycle and replies from the receiver. */
typedef enum { LINK_INITIAL = 0, LINK_PAIRING = 2, LINK_PAIRED = 3 } RadioLinkState;
STATIC_ASSERT(link_state_size, sizeof(RadioLinkState) == 1);

extern RadioLinkState radio_link_state;
extern volatile TxPhase transmit_state;
extern u8 pairing_enabled, peer_synced, link_seen, remote_seq_advanced;
extern u16 active_ticks;
extern PacketCounts packet_counter;

void init_link(void);
void service_tx(void);
void tx_timer(void);
void begin_pairing(void);
void end_pairing(void);

#endif
