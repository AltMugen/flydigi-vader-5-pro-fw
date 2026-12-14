/* Check the firmware CRC in flash one page at a time. */
#include "update.h"
#include "storage.h"

static u32 image_crc_state = ~0u;

/* Reflected CRC-32, polynomial 0xedb88320, four bits per step. */
static const u32 crc4[16] = {
    0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
    0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
};

int check_image_crc(u32 initial, u32 base)
{
    u32 size, stored;
    enum { CRC_BYTES = sizeof stored };
    u8 page[FLASH_PAGE_SIZE], nibbles[2 * FLASH_PAGE_SIZE];
    if (!initial)
        image_crc_state = ~0u;
    else
        image_crc_state = initial;
    flash_read_page(base + IMAGE_LENGTH_OFFSET, sizeof size, (u8 *)&size);
    u16 tail = size % FLASH_PAGE_SIZE;
    u16 pages = size / FLASH_PAGE_SIZE;
    for (int i = 0; i < pages; i++) {
        flash_read_page(base + FLASH_PAGE_SIZE * i, FLASH_PAGE_SIZE, page);
        for (int j = 0; j < FLASH_PAGE_SIZE; j++) {
            nibbles[j * 2] = page[j] & 15;
            nibbles[j * 2 + 1] = page[j] >> 4;
        }
        image_crc_state = crc32_half_cal(image_crc_state, nibbles, crc4, 2 * FLASH_PAGE_SIZE);
    }
    if (tail != CRC_BYTES) {
        flash_read_page(base + size - tail, tail - CRC_BYTES, page);
        for (int j = 0; j < tail - CRC_BYTES; j++) {
            nibbles[j * 2] = page[j] & 15;
            nibbles[j * 2 + 1] = page[j] >> 4;
        }
        image_crc_state = crc32_half_cal(image_crc_state, nibbles, crc4, 2 * (tail - CRC_BYTES));
    }
    flash_read_page(base + size - CRC_BYTES, CRC_BYTES, (u8 *)&stored);
    if (stored != image_crc_state)
        return 1;
    return 0;
}
