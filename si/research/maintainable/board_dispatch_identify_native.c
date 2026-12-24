/* Common entry point for the five recovered normal Main/SI commands.
 * Deliberately excludes mode select, reset/pair. The
 * selected handler validates checksum/header once; unsupported modes cannot
 * accidentally execute a reset. No production substitution. */
#include <stdint.h>
extern void identify_route_native(const uint8_t *,unsigned);
extern void exchange_route_native(const uint8_t *,unsigned);
extern void chunk_route_native(const uint8_t *,unsigned);
extern void display_frame_native(const uint8_t *,unsigned);
void board_dispatch_native(const uint8_t *frame,unsigned length) {
    if (!frame || length!=32) return;
    if (frame[2]==0x23) identify_route_native(frame,length);
    else if (frame[2]==0x24) exchange_route_native(frame,length);
    else if (frame[2]==0x31 || frame[2]==0x33) chunk_route_native(frame,length);
    else if (frame[2]==0x32) display_frame_native(frame,length);
}
