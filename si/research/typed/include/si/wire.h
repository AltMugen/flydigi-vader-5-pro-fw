#ifndef SI_WIRE_H
#define SI_WIRE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SI_FRAME_SIZE = 32, SI_PAYLOAD_SIZE = 27, SI_CHUNK_SIZE = 24 };
typedef enum {
    SI_CMD_SELECT = 0x20, SI_CMD_PAIR = 0x22, SI_CMD_IDENTIFY = 0x23,
    SI_CMD_EXCHANGE = 0x24, SI_CMD_ANIMATION = 0x31, SI_CMD_DISPLAY = 0x32,
    SI_CMD_COLORS = 0x33
} SiCommand;
typedef struct {
    uint8_t sync[2], command, size, payload[SI_PAYLOAD_SIZE], checksum;
} SiFrame;
_Static_assert(sizeof(SiFrame) == SI_FRAME_SIZE, "SI wire size");
typedef enum { SI_CHUNK_ERROR = 1, SI_CHUNK_MORE = 2, SI_CHUNK_COMPLETE = 3 } SiChunkResult;
typedef void (*SiChunkComplete)(void *context, const uint8_t *data, uint16_t length);
typedef struct {
    uint8_t *buffer;
    uint16_t capacity, length;
    uint8_t next;
    SiChunkComplete complete;
    void *context;
} SiChunkAssembler;
uint16_t si_read_le16(const uint8_t *p);
void si_write_le16(uint8_t *p, uint16_t v);
uint8_t si_checksum29(const uint8_t *p);
void si_frame_init(SiFrame *frame, uint8_t command);
bool si_frame_valid(const SiFrame *frame, size_t length);
void si_frame_finish(SiFrame *frame);
SiChunkResult si_chunk_feed(SiChunkAssembler *assembler, const uint8_t *chunk);
#endif
