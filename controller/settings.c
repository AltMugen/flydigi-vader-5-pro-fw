/* Controller settings and the last paired receiver record. */
#include "driver.h"
#include "app.h"
#include "storage.h"

AppConfig app_config;
/* GET_REPORT for feature ID 5 appends these bytes after 04 55 91 01. */
u8 hid_info[4];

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
