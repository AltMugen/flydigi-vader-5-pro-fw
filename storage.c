/* Append-only records for the paired receiver access ID. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "storage.h"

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

int save_unit(void)
{
    return !append_record(RECEIVER_RECORD_BASE, sizeof unit_id, &unit_id, &flash_peer_offset);
}

int clear_unit(void)
{
    u8 *p = (u8 *)&unit_id;
    for (size_t i = 0; i < sizeof unit_id; i++)
        p[i] = 0;
    return !append_record(RECEIVER_RECORD_BASE, sizeof unit_id, &unit_id, &flash_peer_offset);
}
