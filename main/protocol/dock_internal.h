#ifndef MAIN_DOCK_INTERNAL_H
#define MAIN_DOCK_INTERNAL_H

#include "dock.h"
#include "lighting/animation.h"

typedef struct {
    uint8_t cable, connected;
    uint32_t timeout;
    Color lights[12];
} Dock;

void dock_serial_init(void);
void dock_serial_stats(DockStats *stats);
void send_dock_frame(uint8_t command, const uint8_t *data, uint8_t size);
void process_dock_frame(void);

void dock_init(void);
void dock_keep_alive(void);
void dock_tick(uint32_t elapsed);
void set_dock_connected(uint8_t connected);
const Color *dock_colors(void);
Dock *dock_state(void);
void mark_dock_colors(void);
uint8_t dock_colors_pending(void);
void clear_dock_colors(void);
void handle_dock_status(const uint8_t *data, uint8_t size);
void handle_dock_colors(const uint8_t *data, uint8_t size);

#endif
