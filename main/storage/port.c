/* EasyFlash board interface. Settings occupy the last 128 KiB of bank 2. */
#include <easyflash.h>
#include "driver/flash.h"

extern const ef_env default_settings[];
extern const size_t default_setting_count;

EfErrCode ef_port_init(ef_env const **defaults, size_t *count)
{
    *defaults = default_settings;
    *count = default_setting_count;
    return EF_NO_ERR;
}

EfErrCode ef_port_read(uint32_t address, uint32_t *buffer, size_t size)
{
    uint8_t *out = (uint8_t *)buffer;
    while (size--)
        *out++ = *(const uint8_t *)address++;
    return EF_NO_ERR;
}

EfErrCode ef_port_erase(uint32_t address, size_t size)
{
    if (address % EF_ERASE_MIN_SIZE) {
        for (;;) {
        }
    }
    unsigned pages = size / EF_ERASE_MIN_SIZE;
    if (size % EF_ERASE_MIN_SIZE)
        ++pages;

    flash_unlock();
    flash_clear_flags(FLASH_BANK2_FLAGS);
    EfErrCode status = EF_NO_ERR;
    for (unsigned i = 0; i < pages; ++i) {
        watchdog_reload();
        if (flash_erase_page(address) != FLASH_COMPLETE) {
            status = EF_ERASE_ERR;
            break;
        }
        address += EF_ERASE_MIN_SIZE;
    }
    flash_lock();
    return status;
}

EfErrCode ef_port_write(uint32_t address, const uint32_t *buffer, size_t size)
{
    flash_unlock();
    flash_clear_flags(FLASH_BANK2_FLAGS);
    EfErrCode status = EF_NO_ERR;
    for (size_t i = 0; i < size; i += sizeof(*buffer)) {
        if (i % EF_ERASE_MIN_SIZE == 0)
            watchdog_reload();
        flash_program_word(address, *buffer);
        if (*buffer != *(uint32_t *)address) {
            status = EF_WRITE_ERR;
            break;
        }
        address += sizeof(*buffer);
        ++buffer;
    }
    flash_lock();
    return status;
}

void ef_port_env_lock(void)
{
}

void ef_port_env_unlock(void)
{
}

void ef_log_debug(const char *file, long line, const char *format, ...)
{
}

void ef_log_info(const char *format, ...)
{
}
