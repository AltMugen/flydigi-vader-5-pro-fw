#ifndef F5_SETTINGS_H
#define F5_SETTINGS_H
#include "platform.h"

enum { RECEIVER_VERSION_LO = 0x85, RECEIVER_VERSION_HI = 0x04 };
typedef enum {
    PACKET_COUNTS_OFF,
    PACKET_COUNTS_RUNNING,
    PACKET_COUNTS_REPORTED
} ReceiverCountState;

typedef struct {
    u8 channel_stats, report_stats;
    ReceiverCountState packet_counts;
    u8 test_enabled;
} ReceiverConfig;

extern ReceiverConfig receiver_config;

#endif
