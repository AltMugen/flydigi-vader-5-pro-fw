#ifndef MAIN_FLASH_H
#define MAIN_FLASH_H

#include <stm32f10x_flash.h>

#define FLASH_BANK2_FLAGS                                                                          \
    (FLASH_FLAG_BANK2_EOP | FLASH_FLAG_BANK2_PGERR | FLASH_FLAG_BANK2_WRPRTERR)

#endif
