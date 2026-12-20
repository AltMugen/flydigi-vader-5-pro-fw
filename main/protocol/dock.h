#ifndef MAIN_DOCK_H
#define MAIN_DOCK_H

#include <stdint.h>
#include "lighting/animation.h"

typedef struct {
    uint32_t sent, received, accepted, busy, bad_length, bad_checksum;
    uint32_t handled, status, colors, unknown;
    uint8_t pending, size, last_received, last_sent;
} DockStats;

enum { DOCK_STATUS = 1, DOCK_COLORS = 2 };
enum { DOCK_LIGHTS = 1, DOCK_CONNECTION = 2 };

void dock_init(void);
void dock_update(uint32_t elapsed);
uint8_t dock_active(void);
int next_dock_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);
void dock_stats(DockStats *out);

/* Between dock.c and the serial framing in dock_serial.c. */
void dock_serial_init(void);
void send_dock_frame(uint8_t command, const uint8_t *data, uint8_t length);
void process_dock_frame(void);
void handle_dock_status(const uint8_t *data, uint8_t size);
void handle_dock_colors(const uint8_t *data, uint8_t size);

/* The names boot.c and the scheduler still call dock_init() and dock_update()
 * by. */
static inline void feedback_init(void)
{
    dock_init();
}

static inline void feedback_update(uint32_t elapsed)
{
    dock_update(elapsed);
}

#endif
