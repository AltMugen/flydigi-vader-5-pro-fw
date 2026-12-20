#ifndef MAIN_DOCK_SERIAL_H
#define MAIN_DOCK_SERIAL_H

#include <stdint.h>

/* The commands of the dock's frames, in both directions. */
typedef enum { DOCK_STATUS = 1, DOCK_COLORS = 2 } DockCommand;

typedef struct {
    uint32_t sent, received, accepted, busy, bad_length, bad_checksum;
    uint32_t handled, status, colors, unknown;
    uint8_t pending, size, last_received, last_sent;
} DockStats;

void dock_serial_init(void);
void send_dock_frame(DockCommand command, const uint8_t *data, uint8_t length);
void process_dock_frame(void);
void dock_stats(DockStats *out);

#endif
