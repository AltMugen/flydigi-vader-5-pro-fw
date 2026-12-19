/* Append-only records for the paired receiver access ID. */
#include <string.h>
#include "driver.h"
#include "storage.h"
#include "settings.h"

u32 paired_receiver_id;
u32 flash_peer_offset;

int load_record(u32 base, void *dst, u8 size)
{
    u32 marker;
    int offset;
    for (offset = 0; offset < FLASH_SECTOR_SIZE - size; offset += size) {
        flash_read_page(base + offset, sizeof marker, (u8 *)&marker);
        if (marker == FLASH_ERASED_WORD)
            break;
    }
    offset -= size;
    if (offset >= 0) {
        flash_read_page(base + offset, size, dst);
        if (offset > RECORD_COMPACT_AFTER) {
            flash_erase_sector(base);
            sleep_us(10);
            flash_write_page(base, size, dst);
            offset = 0;
        }
    }
    return offset;
}

int append_record(u32 base, u32 size, void *src, u32 *last)
{
    u8 data[RECORD_MAX_SIZE];
    if (size > RECORD_MAX_SIZE)
        return -1;
    const u32 previous = *last;
    const u32 limit = FLASH_SECTOR_SIZE - 2 * size;
    u32 offset;
    if (previous > limit) {
        flash_erase_sector(base);
        offset = 0;
    } else {
        offset = previous + size;
    }
    u8 tries = RECORD_ATTEMPTS;
    while (tries--) {
        u32 addr = base + offset;
        flash_write_page(addr, size, src);
        flash_read_page(addr, size, data);
        if (!memcmp(data, src, size)) {
            *last = offset;
            return 0;
        }
        flash_erase_sector(base);
        offset = 0;
    }
    return -1;
}

int save_receiver_id(void)
{
    return !append_record(RECEIVER_RECORD_BASE, sizeof paired_receiver_id, &paired_receiver_id,
                          &flash_peer_offset);
}

int clear_receiver_id(void)
{
    paired_receiver_id = 0;
    return save_receiver_id();
}
