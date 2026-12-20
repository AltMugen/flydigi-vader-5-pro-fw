#ifndef MAIN_DOCK_H
#define MAIN_DOCK_H

#include <stdbool.h>
#include <stdint.h>

/* The kinds of event next_dock_event() hands out, in the byte at *type. */
typedef enum { DOCK_LIGHTS = 1, DOCK_CONNECTION = 2 } DockEventType;

void dock_init(void);
void dock_update(uint32_t elapsed);
bool dock_active(void);
bool next_dock_event(uint8_t *type, uint8_t *data, uint8_t capacity, uint8_t *length);

/* Called by the framing in dock_serial.c with the payload of a frame. */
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
