/* Host reports, vendor update blocks and complete firmware images. */
#include "update.h"
#include "storage.h"

_attribute_ram_code_sec_ u8 byte_sum(const u8 *p, unsigned n)
{
    u8 sum = 0;
    for (unsigned i = 0; i < n; ++i)
        sum += p[i];
    return sum;
}

/* Reflected CRC-16 over the block index and payload. */
u16 crc16(const u8 *p, unsigned n)
{
    u16 crc = 0xffff;
    for (unsigned i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
    }
    return crc;
}

/* Reflected CRC-32, polynomial 0xedb88320, four bits per step. */
static const u32 crc4[16] = {
    0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
    0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c,
};

static u32 crc32_update(u32 crc, const u8 *data, unsigned length)
{
    for (unsigned i = 0; i < length; ++i) {
        crc ^= data[i];
        crc = (crc >> 4) ^ crc4[crc & 15];
        crc = (crc >> 4) ^ crc4[crc & 15];
    }
    return crc;
}

int check_image_crc(u32 initial, u32 base)
{
    u8 page[FLASH_PAGE_SIZE];
    u32 size, stored;
    flash_read_page(base + IMAGE_LENGTH_OFFSET, sizeof size, (u8 *)&size);
    if (size < sizeof stored || size > IMAGE_SLOT_SIZE)
        return 1;

    u32 length = size - sizeof stored;
    u32 crc = initial ? initial : ~0u;
    for (u32 offset = 0; offset < length; offset += FLASH_PAGE_SIZE) {
        unsigned n = length - offset;
        if (n > sizeof page)
            n = sizeof page;
        flash_read_page(base + offset, n, page);
        crc = crc32_update(crc, page, n);
    }
    flash_read_page(base + length, sizeof stored, (u8 *)&stored);
    return stored != crc;
}
