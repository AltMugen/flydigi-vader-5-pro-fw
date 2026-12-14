#ifndef F5_STORAGE_H
#define F5_STORAGE_H
#include "flash.h"
#include "platform.h"

enum {
    RECORD_COMPACT_AFTER = 3000,
    IMAGE_SLOT_SIZE = 0x10000,
    IMAGE_MARKER_OFFSET = 8,
    FLASH_SECTOR_SIZE = 4096,
    FLASH_PAGE_SIZE = 256,
    IMAGE_LENGTH_OFFSET = 24,
    UNIT_RECORD_BASE = 0x1a000,
    SETTINGS_BASE = 0x1f000,
    RECORD_MAX_SIZE = 64,
    RECORD_ATTEMPTS = 2
};

#define IMAGE_MARKER      0x544c4e4bu
#define FLASH_ERASED_WORD 0xffffffffu
#define FLASH_ERASED_BYTE 0xff

extern int load_record(u32 base, void *dst, u8 size);
extern int append_record(u32 base, u32 size, void *src, u32 *last);
extern int check_image_crc(u32 initial, u32 base);

#endif
