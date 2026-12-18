#ifndef MAIN_FLASH_H
#define MAIN_FLASH_H

#include <stdint.h>

typedef enum {
    FLASH_BUSY = 1, FLASH_PROGRAM_ERROR, FLASH_PROTECTED, FLASH_COMPLETE, FLASH_TIMEOUT
} FlashStatus;

#define FLASH_BANK2_FLAGS 0x80000034u

void flash_unlock(void);
void flash_lock(void);
void flash_clear_flags(uint32_t flags);
FlashStatus flash_erase_page(uint32_t address);
FlashStatus flash_program_word(uint32_t address, uint32_t value);
void watchdog_reload(void);

#endif
