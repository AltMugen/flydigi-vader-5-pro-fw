/* EasyFlash board interface. Settings occupy the last 128 KiB of bank 2. */
#include "storage/port.h"
#include "storage/keys.h"
#include "driver/flash.h"
#include "driver/irq.h"
#include <stm32f10x_iwdg.h>
#include <stdbool.h>

/* What EasyFlash writes after it has formatted an area without one valid
 * sector. With an empty list it stops for good there, before the watchdog
 * runs. So the list has one entry, the slot, with the value it has when it is
 * not stored. */
static const uint8_t first_slot = 0;
static const ef_env default_settings[] = {
    {.key = SLOT_KEY, .value = (void *)&first_slot, .value_len = sizeof(first_slot)},
};

/* The F5 starts with the backup slot and resets this pointer after ENV init. */
uint32_t backup_start = 0x08090000;

EfErrCode ef_iap_init(void)
{
    backup_start = EF_START_ADDR + ENV_AREA_SIZE;
    return EF_NO_ERR;
}

EfErrCode ef_port_init(const ef_env **defaults, size_t *count)
{
    *defaults = default_settings;
    *count = sizeof(default_settings) / sizeof(*default_settings);
    return EF_NO_ERR;
}

EfErrCode ef_port_read(uint32_t address, uint32_t *buffer, size_t size)
{
    uint8_t *out = (uint8_t *)buffer;
    while (size--)
        *out++ = *(const uint8_t *)address++;
    return EF_NO_ERR;
}

/* An update report erases and programs the flash from the USB interrupt, with
 * the same controller, and locks it at the end. So USB waits while the
 * controller is open here, and the controller is locked whenever USB may come
 * in. The host sees a slower answer. That is why a page or a word is the most
 * done in one go: a whole record would keep USB out for longer. */
static bool open_flash(void)
{
    bool usb = irq_hold(USB_LP_CAN1_RX0_IRQn);
    FLASH_Unlock();
    return usb;
}

static void close_flash(bool usb)
{
    FLASH_Lock();
    irq_release(USB_LP_CAN1_RX0_IRQn, usb);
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

    for (unsigned i = 0; i < pages; ++i) {
        IWDG_ReloadCounter();
        bool usb = open_flash();
        if (i == 0)
            FLASH_ClearFlag(FLASH_BANK2_FLAGS);
        FLASH_Status status = FLASH_ErasePage(address);
        close_flash(usb);
        if (status != FLASH_COMPLETE)
            return EF_ERASE_ERR;
        address += EF_ERASE_MIN_SIZE;
    }
    return EF_NO_ERR;
}

EfErrCode ef_port_write(uint32_t address, const uint32_t *buffer, size_t size)
{
    for (size_t i = 0; i < size; i += sizeof(*buffer)) {
        if (i % EF_ERASE_MIN_SIZE == 0)
            IWDG_ReloadCounter();
        bool usb = open_flash();
        if (i == 0)
            FLASH_ClearFlag(FLASH_BANK2_FLAGS);
        FLASH_ProgramWord(address, *buffer);
        close_flash(usb);
        if (*buffer != *(uint32_t *)address)
            return EF_WRITE_ERR;
        address += sizeof(*buffer);
        ++buffer;
    }
    return EF_NO_ERR;
}

void ef_port_env_lock(void) {}

void ef_port_env_unlock(void) {}

void ef_log_info(const char *format, ...) {}
