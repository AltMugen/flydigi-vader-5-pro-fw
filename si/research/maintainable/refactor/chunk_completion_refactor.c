/* Fragment collection with a typed completion callback. No transport here. */
#include <stdint.h>
#include <stddef.h>
extern void *stock_memcpy(void *,const void *,unsigned);
typedef void (*ChunkComplete)(const uint8_t *,uint16_t);
typedef struct {
    uint8_t *buffer;
    uint16_t capacity;
    uint8_t next, reserved;
    uint16_t used, reserved2;
    ChunkComplete complete;
} Chunk;
_Static_assert(sizeof(Chunk)==16 && offsetof(Chunk,complete)==12 &&
               offsetof(Chunk,used)==8,"stock chunk ABI");
unsigned chunk_native(Chunk *state,const uint8_t *frame) {
    if (!state || !frame || !state->buffer || !state->complete) return 1;
    unsigned total=frame[1];
    unsigned count=frame[2];
    if (!total || !count || count>24 || frame[0]!=state->next ||
        (unsigned)state->used+count>state->capacity) {
        state->next=0;
        state->used=0;
        return 1;
    }
    state->next=(uint8_t)(frame[0]+1);
    stock_memcpy(state->buffer+state->used,frame+3,count);
    state->used=(uint16_t)(state->used+count);
    if (state->next>=total) {
        state->complete(state->buffer,state->used);
        state->next=0;
        state->used=0;
        return 3;
    }
    return 2;
}
