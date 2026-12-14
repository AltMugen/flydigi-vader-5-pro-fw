/* Reflected image checksum, stock 1.0.4.8. For offline comparison only. */
#include "platform.h"
#include "storage.h"

extern u32 crc32_half_cal(u32, const u8 *, const u32 *, int);
extern const u32 crc4[16];
extern u32 image_crc_state;

int check_image_crc(u32 initial, u32 base)
{
    u32 size, stored;
    u8 page[FLASH_PAGE_SIZE], nibbles[(FLASH_PAGE_SIZE * 2)];
    if (!initial)
        image_crc_state = ~0u;
    else
        image_crc_state = initial;
    flash_read_page(base + IMAGE_LENGTH_OFFSET, 4, (u8 *)&size);
    u16 tail = size % FLASH_PAGE_SIZE;
    u16 pages = size / FLASH_PAGE_SIZE;
    for (int i = 0; i < pages; i++) {
        flash_read_page(base + FLASH_PAGE_SIZE * i, FLASH_PAGE_SIZE, page);
        for (int j = 0; j < FLASH_PAGE_SIZE; j++) {
            nibbles[j * 2] = page[j] & 15;
            nibbles[j * 2 + 1] = page[j] >> 4;
        }
        image_crc_state = crc32_half_cal(image_crc_state, nibbles, crc4, (FLASH_PAGE_SIZE * 2));
    }
    if (tail != 4) {
        flash_read_page(base + size - tail, tail - 4, page);
        for (int j = 0; j < tail - 4; j++) {
            nibbles[j * 2] = page[j] & 15;
            nibbles[j * 2 + 1] = page[j] >> 4;
        }
        image_crc_state = crc32_half_cal(image_crc_state, nibbles, crc4, 2 * (tail - 4));
    }
    flash_read_page(base + size - 4, 4, (u8 *)&stored);
    if (stored != image_crc_state)
        return 1;
    return 0;
}
