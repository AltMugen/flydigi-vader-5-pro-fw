#ifndef F5_SCHEDULER_H
#define F5_SCHEDULER_H

#include "queue.h"

extern Queue radio_tx_queue, usb_reply_queue;
extern u8 sequence;

void init_queues(void);
void save_pending(const u8 *data, u8 length);
void invalidate_queued_reply(void);
void invalidate_vibration_reply(void);
void schedule_response(void);
void stage_response(void);
void commit_response(void);
void acknowledge_response(u8 seq);

#endif
