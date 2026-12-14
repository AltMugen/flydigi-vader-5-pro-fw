/* Offline stock reconstruction. This translation unit is never run on a device. */
#include "platform.h"
#include "b80_registers.h"
#include "storage.h"
enum { BLOCK_DATA_BYTES = 16, BLOCK_CRC_OFFSET = 18, BLOCK_WIRE_BYTES = 20 };
/* These descriptions come from the observed return paths. */
enum {
    ERR_INDEX = 1,
    ERR_BLOCK_CRC = 3,
    ERR_HEADER_READBACK = 4,
    ERR_IMAGE_CRC = 7,
    ERR_LENGTH = 9,
    ERR_MARKER = 10,
    ERR_IMAGE_SIZE = 11
};

extern u32 session_tick, image_slot, update_offset, update_size;
extern u16 update_word, update_index;
extern u8 vendor_active, update_error, update_active;

extern union {
    u8 bytes[BLOCK_DATA_BYTES];
    u32 words[4];
} first_block __attribute__((aligned(4))); /* 0x843048, word access at offset 8 */

extern void reset_usb_queue(void);
extern int reply_and_restart(u8);
extern u32 crc16(const u8 *, int);
extern int memcmp(const void *, const void *, unsigned);
extern void *memcpy(void *, const void *, unsigned);

typedef struct {
    u16 index;
    u8 bytes[BLOCK_DATA_BYTES];
    u16 crc;
} __attribute__((packed, may_alias)) Block;

typedef struct {
    u8 tag[2];
    u16 length;
    Block blocks[];
} __attribute__((packed, may_alias)) Message;

typedef char check_block_layout[sizeof(Block) == BLOCK_WIRE_BYTES &&
                                        __builtin_offsetof(Block, crc) == BLOCK_CRC_OFFSET
                                    ? 1
                                    : -1];

FN(update_request)
u8 update_request(u8 *raw)
{
    Message *m = (Message *)raw;
    Block *p = m->blocks;
    /* Keep the block pointer live across the header checks. */
    __asm__("" : "+r"(p));
    u16 index = raw[4] | ((u8 *)p)[1] << 8;
    if (__builtin_expect(index == UPDATE_BEGIN, 0) && m->length == 2) {
        session_tick = SYSTEM_TICK;
        vendor_active = 1;
        reset_usb_queue();
        TIMER_CTRL &= ~(u32)UPDATE_TIMER_BIT;
        update_word = 0;
        update_offset = 0;
        update_index = 0;
        update_size = 0;
        update_error = 0;
        flash_erase_sector(image_slot);
        TIMER_CTRL &= ~(u32)UPDATE_TIMER_BIT;
        update_active = 1;
        session_tick = SYSTEM_TICK;
        vendor_active = 1;
    } else if (!update_error) {
        u16 length;
        if (__builtin_expect(index == UPDATE_END, 0)) {
            length = m->length;
            if (length != 6)
                goto process;
            /* Hold the aligned first-block address across both callbacks. */
            register u8 *block __asm__("r4") = first_block.bytes;
            __asm__("" : "+r"(block));
            if (((u32 *)block)[2] != IMAGE_MARKER)
                return update_error = ERR_MARKER;
            if (__builtin_expect(!!(update_size & (BLOCK_DATA_BYTES - 1)), 0)) {
                if ((update_size & ~(u32)(BLOCK_DATA_BYTES - 1)) != update_index * BLOCK_DATA_BYTES)
                    return update_error = ERR_IMAGE_SIZE;
            } else if (update_size != (update_index + 1) * BLOCK_DATA_BYTES)
                return update_error = ERR_IMAGE_SIZE;
            u8 check[BLOCK_DATA_BYTES];
            flash_write_page(image_slot, BLOCK_DATA_BYTES, block);
            flash_read_page(image_slot, BLOCK_DATA_BYTES, check);
            if (memcmp(check, block, BLOCK_DATA_BYTES)) {
                flash_erase_sector(image_slot);
                return update_error = ERR_HEADER_READBACK;
            }
            u32 cleared_marker = 0;
            if (check_image_crc(~0u, image_slot)) {
                flash_erase_sector(image_slot);
                return update_error = ERR_IMAGE_CRC;
            }
            flash_write_page(IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET - image_slot,
                             sizeof cleared_marker, &cleared_marker);
            reply_and_restart(0);
        } else {
            length = m->length;
        process:
            if (length % BLOCK_WIRE_BYTES) {
                update_error = ERR_LENGTH;
            } else {
                u8 count = length / BLOCK_WIRE_BYTES;
                /* Keep the upper bound loop-invariant. */
                u32 max_size = IMAGE_SLOT_SIZE;
                __asm__("" : "+r"(max_size));
                for (u8 i = 0; i < count; i++) {
                    if (crc16((const u8 *)p, BLOCK_CRC_OFFSET) != p->crc)
                        return update_error = ERR_BLOCK_CRC;
                    if (!p->index) {
                        memcpy(first_block.bytes, p->bytes, BLOCK_DATA_BYTES);
                        update_index = 0;
                    } else {
                        if (__builtin_expect(update_index + 1 != p->index, 0))
                            return update_error = ERR_INDEX;
                        update_index = p->index;
                        if (update_index == 1) {
                            update_size = p->bytes[8] | ((u32)p->bytes[9] << 8) |
                                          ((u32)p->bytes[10] << 16) | ((u32)p->bytes[11] << 24);
                            if (update_size > max_size)
                                return update_error = ERR_IMAGE_SIZE;
                        }
                        if (update_offset > update_size)
                            return update_error = ERR_IMAGE_SIZE;
                        if (!update_error) {
                            if (!(update_offset & (FLASH_SECTOR_SIZE - 1)))
                                flash_erase_sector(image_slot + update_offset);
                            flash_write_page(image_slot + update_offset, BLOCK_DATA_BYTES,
                                             p->bytes);
                        }
                    }
                    update_offset += BLOCK_DATA_BYTES;
                    p++;
                    __asm__("" : "+r"(p));
                }
            }
        }
    }
    return update_error;
}