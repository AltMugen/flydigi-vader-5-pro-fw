#ifndef MAIN_DOCK_H
#define MAIN_DOCK_H

#include <stdint.h>

typedef struct {
    uint32_t sent, received, accepted, busy, bad_length, bad_checksum;
    uint32_t handled, status, colors, unknown;
    uint8_t pending, size, last_received, last_sent;
} DockStats;

uint8_t dock_active(void);
void dock_stats(DockStats *stats);

#endif
