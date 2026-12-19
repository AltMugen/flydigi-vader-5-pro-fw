#ifndef F5_PAIRING_H
#define F5_PAIRING_H
#include "radio.h"

extern volatile u32 receiver_id;
extern u32 pairing_access_code, peer;
extern u8 pairing;
extern int (*pair_callback)(const PairPacket *);

void init_receiver(void);
int accept_pair(const RxSlot *rx);
void expire_pairing(void);

#endif
