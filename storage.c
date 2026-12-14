/* Reconstructed stock flash access through SDK callbacks. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "storage.h"

extern void sleep_us(u32), fill_random(int, u8 *);
extern void rf_update_internal_cap(u8);
extern void poll_usb(void), analog_write(u8, u8), start_reboot(void);
extern int send_vendor(const u8 *, u8);
extern u8 settings_15;
extern u32 image_slot, image_crc;

FN(load_record)
int load_record(u32 base, void *dst, u8 size)
{
    u32 marker;
    int limit = FLASH_SECTOR_SIZE - size;
    u32 *probe = &marker;
    /* Retain the marker pointer across reads and keep the sector base live.
     * Both constraints are empty and emit no instructions. */
    __asm__("" : "+r"(probe) : "r"(base));
    __asm__("" : : "r"(base));

    int offset;
    for (offset = 0; __builtin_expect(offset < limit, 1); offset += size) {
        flash_read_page(base + offset, 4, probe);
        if (marker == FLASH_ERASED_WORD)
            break;
    }
    offset -= size;
    if (offset >= 0) {
        flash_read_page(base + offset, size, dst);
        if (offset > RECORD_COMPACT_AFTER) {
            flash_erase_sector(base);
            sleep_us(10);
            flash_write_page(base, size, dst);
            offset = 0;
        }
    }
    return offset;
}

FN(load_settings)
void load_settings(void)
{
    flash_read_page(SETTINGS_BASE, sizeof tx_settings, tx_settings.bytes);
    if (tx_settings.id == FLASH_ERASED_WORD) {
        fill_random(4, tx_settings.bytes);
        flash_write_page(SETTINGS_BASE, 4, tx_settings.bytes);
    }
    if (tx_settings.bytes[SETTING_PAIR_POWER] == FLASH_ERASED_BYTE)
        tx_settings.bytes[SETTING_PAIR_POWER] = 191;
    if (tx_settings.bytes[SETTING_TX_POWER] == FLASH_ERASED_BYTE)
        tx_settings.bytes[SETTING_TX_POWER] = 43;
    if (tx_settings.bytes[11] == FLASH_ERASED_BYTE)
        tx_settings.bytes[11] = 168;
    if (tx_settings.bytes[15] == FLASH_ERASED_BYTE)
        settings_15 = 8;
    else
        settings_15 = tx_settings.bytes[15];
    if (tx_settings.bytes[SETTING_CAP] != FLASH_ERASED_BYTE)
        rf_update_internal_cap(tx_settings.bytes[SETTING_CAP]);
}

FN(reply_and_restart)
int reply_and_restart(u8 status)
{
    u32 tick = SYSTEM_TICK;

    struct __attribute__((aligned(4))) {
        u8 id, command;
        u16 size;
        u8 type, marker, status, rest[57];
    } r;

    r.id = 5;
    r.command = 2;
    r.size = 3;
    r.type = 6;
    r.marker = 255;
    r.status = status;
    /* Stock code initializes only the header before writing all 64 bytes. */
    u8 done = 0;
    int result = 0;
    for (;;) {
        poll_usb();
        if (SYSTEM_TICK - tick > 800000) {
            tick = SYSTEM_TICK;
            if (done)
                break;
            result = send_vendor((const u8 *)&r, 64);
            if (result)
                done = 1;
        }
    }
    analog_write(0x3b, 10);
    start_reboot();
    return result;
}

FN(read_image_crc)
int read_image_crc(void)
{
    IRQ_ENABLE &= 0;
    u32 marker = 0;
    flash_read_page(IMAGE_MARKER_OFFSET, 4, &marker);
    if (marker == IMAGE_MARKER)
        image_slot = IMAGE_SLOT_SIZE;
    u32 size = 0;
    flash_read_page(IMAGE_SLOT_SIZE + IMAGE_LENGTH_OFFSET - image_slot, 4, &size);
    flash_read_page(size + 0xfffc - image_slot, 4, &image_crc);
    return 1;
}

extern int memcmp(const void *, const void *, u32);

FN(append_record)
int append_record(u32 base, u32 size, void *src, u32 *last)
{
    u8 data[RECORD_MAX_SIZE];
    if (size > RECORD_MAX_SIZE)
        return -1;
    const u32 previous = *last;
    const u32 limit = FLASH_SECTOR_SIZE - 2 * size;
    /* No instructions emitted. Keep both operands in registers before computing
     * the next offset, as in the stock TC32 build. */
    __asm__("" : : "r"(limit), "r"(previous));
    u32 offset = previous + size;
    if (previous > limit) {
        flash_erase_sector(base);
        offset = 0;
    }
    u8 tries = RECORD_ATTEMPTS;
    while (tries--) {
        u32 addr = base + offset;
        flash_write_page(addr, size, src);
        flash_read_page(addr, size, data);
        if (!memcmp(data, src, size)) {
            *last = offset;
            return 0;
        }
        flash_erase_sector(base);
        offset = 0;
    }
    return -1;
}
