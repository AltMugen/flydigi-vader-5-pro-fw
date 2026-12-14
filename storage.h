#ifndef F5_STORAGE_H
#define F5_STORAGE_H
#include "platform.h"

enum {
    FLASH_SECTOR_SIZE = 4096,
    FLASH_PAGE_SIZE = 256,
    IMAGE_LENGTH_OFFSET = 24,
    UNIT_RECORD_BASE = 0x1a000,
    SETTINGS_BASE = 0x1f000,
    RECORD_MAX_SIZE = 64,
    RECORD_ATTEMPTS = 2
};

#define FLASH_ERASED_WORD 0xffffffffu
#define FLASH_ERASED_BYTE 0xff

extern void (*flash_read_page)(u32, u32, void *);
extern void (*flash_write_page)(u32, u32, void *);
extern void flash_erase_sector(u32);
extern int load_record(u32 base, void *dst, u8 size);
extern int append_record(u32 base, u32 size, void *src, u32 *last);
extern int check_image_crc(u32 initial, u32 base);

#endif
