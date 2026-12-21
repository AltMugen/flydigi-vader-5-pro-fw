#include "usb/image.h"
#include "base/bytes.h"
#include "usb/regions.h"
#include <stm32f10x_flash.h>
#include <stdbool.h>

enum { PAGE_MASK = 0xfff, WRITE_TIMEOUT = 0x70000000 };

static inline void clear_flags(void)
{
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
    FLASH_ClearFlag(FLASH_FLAG_BANK2_EOP | FLASH_FLAG_BANK2_PGERR | FLASH_FLAG_BANK2_WRPRTERR);
}

/* The offset and the size come from the host. Without this check an offset
 * that wraps around reaches the running application, the boot code or the
 * settings. */
bool image_contains(ImageSlot slot, uint32_t offset, uint32_t size)
{
    const FlashRegion *region = image_regions[slot];
    uint32_t length = region->last - region->start + 1;
    return offset <= length && size <= length - offset;
}

bool image_erase(ImageSlot slot, uint32_t offset, uint32_t size)
{
    if (!image_contains(slot, offset, size))
        return false;
    uint32_t start = image_regions[slot]->start + offset;
    uint32_t page = start & ~PAGE_MASK;
    /* The last page is included even at an exact page boundary, as the
     * factory loader does, but never the page after the slot. */
    uint32_t last = (start + size) | PAGE_MASK;
    if (last > image_regions[slot]->last)
        last = image_regions[slot]->last;
    FLASH_Unlock();
    clear_flags();
    bool done = true;
    while (page <= last) {
        FLASH_Status status = FLASH_ErasePage(page);
        if (status != FLASH_COMPLETE) {
            done = false;
            break;
        }
        page += PAGE_MASK + 1;
    }
    FLASH_Lock();
    return done;
}

static inline bool program(uint32_t address, const uint8_t *source, uint32_t size)
{
    volatile uint16_t *dest = (volatile uint16_t *)address;
    uint32_t end = address + size;
    bool done = true;

    /* Flash takes whole halfwords, even for an odd byte count. The bytes of a
     * report follow its ID, so they start at an odd address. */
    FLASH->CR |= FLASH_CR_PG;
    while ((uint32_t)dest < end) {
        *dest = get_le16(source);
        source += 2;
        FLASH_Status status = FLASH_WaitForLastOperation(WRITE_TIMEOUT);
        if (status != FLASH_COMPLETE) {
            done = false;
            break;
        }
        ++dest;
    }
    FLASH->CR &= ~(uint32_t)FLASH_CR_PG;
    return done;
}

static bool begin_write(void)
{
    FLASH_Unlock();
    clear_flags();
    FLASH_Status status = FLASH_WaitForLastOperation(WRITE_TIMEOUT);
    if (status != FLASH_COMPLETE)
        return false;
    return true;
}

bool image_write(ImageSlot slot, uint32_t offset, const uint8_t *source, uint32_t size)
{
    /* The flash takes halfwords at even addresses and nothing else. An odd size
     * is fine: the last halfword then brings the byte after the data along. */
    if (offset % 2 || !image_contains(slot, offset, size))
        return false;
    uint32_t address = image_regions[slot]->start + offset;
    bool done = false;
    if (begin_write())
        done = program(address, source, size);
    FLASH_Lock();
    return done;
}

bool image_metadata(ImageSlot slot, const uint8_t *source, uint32_t size)
{
    uint32_t address = image_regions[slot]->metadata;
    bool done = false;
    FLASH_Unlock();
    clear_flags();
    if (FLASH_ErasePage(address) == FLASH_COMPLETE) {
        clear_flags();
        done = program(address, source, size);
    }
    FLASH_Lock();
    return done;
}
