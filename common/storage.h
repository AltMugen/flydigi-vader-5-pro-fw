#ifndef F5_STORAGE_H
#define F5_STORAGE_H
#include "flash.h"
#include "platform.h"

enum { FLASH_SECTOR_SIZE = 4096, FLASH_PAGE_SIZE = 256 };
enum { IMAGE_SLOT_SIZE = 0x10000, IMAGE_MARKER_OFFSET = 8, IMAGE_LENGTH_OFFSET = 24 };
enum { RECEIVER_RECORD_BASE = 0x1a000, SETTINGS_BASE = 0x1f000 };

/* The second slot ends where the first record stored above it begins. */
#ifdef F5_CONTROLLER
enum { IMAGE_MAX_SIZE = RECEIVER_RECORD_BASE - IMAGE_SLOT_SIZE };
#else
enum { IMAGE_MAX_SIZE = SETTINGS_BASE - IMAGE_SLOT_SIZE };
#endif
enum { RECORD_MAX_SIZE = 64, RECORD_ATTEMPTS = 2, RECORD_COMPACT_AFTER = 3000 };

#define IMAGE_MARKER      0x544c4e4bu
#define FLASH_ERASED_WORD 0xffffffffu
#define FLASH_ERASED_BYTE 0xff

void fill_random(int n, u8 *dst);

/* Only the ID at the start of an erased settings record is programmed. */
static inline void generate_device_id(u8 *record)
{
    fill_random(sizeof(u32), record);
    flash_write_page(SETTINGS_BASE, sizeof(u32), record);
}

int load_record(u32 base, void *dst, u8 size);
int append_record(u32 base, u32 size, void *src, u32 *last);
int check_image_crc(u32 initial, u32 base);

#endif
