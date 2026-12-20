#include "usb/image.h"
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

int image_erase(ImageSlot slot, uint32_t offset, uint32_t size)
{
    if (!image_contains(slot, offset, size))
        return 1;
    uint32_t start = image_regions[slot]->start + offset;
    uint32_t page = start & ~PAGE_MASK;
    /* The last page is included even at an exact page boundary, as the
     * factory loader does, but never the page after the slot. */
    uint32_t last = (start + size) | PAGE_MASK;
    if (last > image_regions[slot]->last)
        last = image_regions[slot]->last;
    FLASH_Unlock();
    clear_flags();
    int error = 0;
    while (page <= last) {
        FLASH_Status status = FLASH_ErasePage(page);
        if (status != FLASH_COMPLETE) {
            error = 1;
            break;
        }
        page += PAGE_MASK + 1;
    }
    FLASH_Lock();
    return error;
}

static inline int program(uint32_t address, const uint8_t *source, uint32_t size)
{
    volatile uint16_t *dest = (volatile uint16_t *)address;
    uint32_t end = address + size;
    int error = 0;

    /* Flash takes whole halfwords, even for an odd byte count. The HID
       payload may start on an odd SRAM address (Cortex-M3 LDRH). */
    FLASH->CR |= FLASH_CR_PG;
    while ((uint32_t)dest < end) {
        *dest = *(const uint16_t *)source;
        source += 2;
        FLASH_Status status = FLASH_WaitForLastOperation(WRITE_TIMEOUT);
        if (status != FLASH_COMPLETE) {
            error = 1;
            break;
        }
        ++dest;
    }
    FLASH->CR &= ~(uint32_t)FLASH_CR_PG;
    return error;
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

int image_write(ImageSlot slot, uint32_t offset, const uint8_t *source, uint32_t size)
{
    if (!image_contains(slot, offset, size))
        return 1;
    uint32_t address = image_regions[slot]->start + offset;
    int error = 1;
    if (begin_write())
        error = program(address, source, size);
    FLASH_Lock();
    return error;
}

int image_metadata(ImageSlot slot, const uint8_t *source, uint32_t size)
{
    uint32_t address = image_regions[slot]->metadata;
    int error = 1;
    FLASH_Unlock();
    clear_flags();
    if (FLASH_ErasePage(address) == FLASH_COMPLETE) {
        clear_flags();
        error = program(address, source, size);
    }
    FLASH_Lock();
    return error;
}
