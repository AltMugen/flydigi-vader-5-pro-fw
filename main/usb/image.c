#include "image.h"
#include <stm32f10x_flash.h>

enum { PAGE_MASK = 0xfff, WRITE_TIMEOUT = 0x70000000 };

static inline void clear_flags(void)
{
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
    FLASH_ClearFlag(FLASH_FLAG_BANK2_EOP | FLASH_FLAG_BANK2_PGERR | FLASH_FLAG_BANK2_WRPRTERR);
}

int image_erase(uint8_t slot, uint32_t offset, uint32_t size)
{
    uint32_t start = image_regions[slot]->start + offset;
    uint32_t page = start & ~PAGE_MASK;
    /* The last page is included even at an exact page boundary. */
    uint32_t last = (start + size) | PAGE_MASK;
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
