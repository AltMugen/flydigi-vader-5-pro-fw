#ifndef MAIN_DOCK_H
#define MAIN_DOCK_H

#include <stdint.h>

typedef struct {
    uint32_t sent, received, accepted, busy, bad_length, bad_checksum;
    uint32_t handled, status, colors, unknown;
    uint8_t pending, size, last_received, last_sent;
} DockStats;

enum { DOCK_STATUS = 1, DOCK_COLORS = 2 };
enum { DOCK_LIGHTS = 1, DOCK_CONNECTION = 2 };

void feedback_init(void);
void feedback_update(uint32_t elapsed);
void post_dock_status(uint8_t active, uint8_t first, uint8_t second, uint8_t connected);
uint8_t dock_active(void);
int next_dock_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);
void dock_stats(DockStats *stats);

#endif
