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

/* B80 drivers/flash.h declares both callbacks with a byte buffer. */
typedef void (*FlashPage)(unsigned long, unsigned long, u8 *);
extern FlashPage flash_read_page, flash_write_page;
extern void flash_erase_sector(unsigned long);
extern int load_record(u32 base, void *dst, u8 size);
extern int append_record(u32 base, u32 size, void *src, u32 *last);
extern int check_image_crc(u32 initial, u32 base);

#endif
