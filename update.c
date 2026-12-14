/* Vendor USB requests and the firmware update protocol. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"
#include "storage.h"

Queue queue0 = {80, 4, 0, 0, queue0_storage};

enum { VENDOR_REPORT_ID = 5 };

typedef struct {
    u8 id, command;
    u16 length;
    u8 bytes[VENDOR_SIZE - 4];
} VendorFrame;

enum { BLOCK_DATA_BYTES = 16, BLOCK_CRC_OFFSET = 18, BLOCK_WIRE_BYTES = 20 };
/* These descriptions come from the observed return paths. */
enum {
    ERR_INDEX = 1,
    ERR_BLOCK_CRC = 3,
    ERR_HEADER_READBACK = 4,
    ERR_IMAGE_CRC = 7,
    ERR_LENGTH = 9,
    ERR_MARKER = 10,
    ERR_IMAGE_SIZE = 11
};

typedef struct {
    u16 index;
    u8 bytes[BLOCK_DATA_BYTES];
    u16 crc;
} __attribute__((may_alias)) Block;

typedef struct {
    u8 tag[2];
    u16 length;
    Block blocks[];
} __attribute__((may_alias)) Message;

typedef char check_block_layout
    [sizeof(Block) == BLOCK_WIRE_BYTES && offsetof(Block, crc) == BLOCK_CRC_OFFSET ? 1 : -1];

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

int read_image_crc(void)
{
    IRQ_ENABLE &= 0;
    u32 marker = 0;
    flash_read_page(IMAGE_MARKER_OFFSET, 4, (u8 *)&marker);
    if (marker == IMAGE_MARKER)
        image_slot = IMAGE_SLOT_SIZE;
    u32 size = 0;
    flash_read_page(IMAGE_SLOT_SIZE + IMAGE_LENGTH_OFFSET - image_slot, 4, (u8 *)&size);
    flash_read_page(size + 0xfffc - image_slot, 4, (u8 *)defaults);
    return 1;
}

void reset_usb_queue(void)
{
    queue_reset(&queue0);
}

u8 update_request(u8 *raw)
{
    Message *m = (Message *)raw;
    u8 *wire = (u8 *)m->blocks;
    u32 index = wire[0];
    index |= (u32)wire[1] << 8;
    if (index == UPDATE_BEGIN && m->length == 2) {
        session_tick = SYSTEM_TICK;
        vendor_active = 1;
        reset_usb_queue();
        TIMER_CTRL &= ~(u32)UPDATE_TIMER_BIT;
        update_word = 0;
        update_offset = 0;
        update_index = 0;
        update_size = 0;
        update_error = 0;
        flash_erase_sector(image_slot);
        TIMER_CTRL &= ~(u32)UPDATE_TIMER_BIT;
        update_active = 1;
        session_tick = SYSTEM_TICK;
        vendor_active = 1;
    } else if (!update_error) {
        if (index == UPDATE_END && m->length == 6) {
            if (first_block.words[2] != IMAGE_MARKER)
                return update_error = ERR_MARKER;
            if (!(update_size & (BLOCK_DATA_BYTES - 1))) {
                if ((update_index + 1) * BLOCK_DATA_BYTES != (int)update_size)
                    return update_error = ERR_IMAGE_SIZE;
            } else if ((update_size & ~(u32)(BLOCK_DATA_BYTES - 1)) !=
                       update_index * BLOCK_DATA_BYTES)
                return update_error = ERR_IMAGE_SIZE;
            u8 check[BLOCK_DATA_BYTES];
            flash_write_page(image_slot, BLOCK_DATA_BYTES, first_block.bytes);
            flash_read_page(image_slot, BLOCK_DATA_BYTES, check);
            if (memcmp(check, first_block.bytes, BLOCK_DATA_BYTES)) {
                flash_erase_sector(image_slot);
                return update_error = ERR_HEADER_READBACK;
            }
            u32 cleared_marker = 0;
            if (!check_image_crc(~0u, image_slot)) {
                flash_write_page(IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET - image_slot,
                                 sizeof cleared_marker, (u8 *)&cleared_marker);
                reply_and_restart(0);
            } else {
                flash_erase_sector(image_slot);
                return update_error = ERR_IMAGE_CRC;
            }
        } else {
            const u16 length = m->length;
            if (length % BLOCK_WIRE_BYTES)
                return update_error = ERR_LENGTH;

            u8 count = length / BLOCK_WIRE_BYTES;

            for (u8 i = 0; i < count; i++) {
                Block *cur = (Block *)&wire[i * BLOCK_WIRE_BYTES];
                if (crc16((const u8 *)cur, BLOCK_CRC_OFFSET) == cur->crc) {
                    if (!cur->index) {
                        memcpy(first_block.bytes, cur->bytes, BLOCK_DATA_BYTES);
                        update_index = 0;
                    } else {
                        if (update_index + 1 != cur->index)
                            return update_error = ERR_INDEX;
                        update_index = cur->index;
                        if (update_index == 1) {
                            update_size = cur->bytes[8] | ((u32)cur->bytes[9] << 8) |
                                          ((u32)cur->bytes[10] << 16) | ((u32)cur->bytes[11] << 24);
                            if (update_size > IMAGE_SLOT_SIZE) {
                                return update_error = ERR_IMAGE_SIZE;
                            }
                        }
                        if (update_offset > update_size) {
                            return update_error = ERR_IMAGE_SIZE;
                        }
                        if (!update_error) {
                            if (!(update_offset & (FLASH_SECTOR_SIZE - 1)))
                                flash_erase_sector(image_slot + update_offset);
                            flash_write_page(image_slot + update_offset, BLOCK_DATA_BYTES,
                                             cur->bytes);
                        }
                    }
                    update_offset += BLOCK_DATA_BYTES;
                } else {
                    return update_error = ERR_BLOCK_CRC;
                }
            }
        }
    }
    return update_error;
}

void handle_vendor(u8 *raw, u16 n)
{
    VendorFrame *p = (VendorFrame *)raw;
    if (n > sizeof(control_data))
        return;
    /* TC32 GCC 4.5 folds the bounds to a single comparison in this order. */
    if (n < sizeof(*p) || p->id > VENDOR_REPORT_ID || p->id < VENDOR_REPORT_ID)
        return;
    if (p->command == 1) {
        if (!p->length) {
            p->length = 8;
            memcpy(p->bytes, defaults + 1, 4);
            memcpy(p->bytes + 4, defaults, 4);
        }
    } else if (p->command == 2) {
        u8 result = update_request(raw);
        if (result)
            reply_and_restart(result);
    }
    if (!send_vendor(raw, sizeof(*p))) {
        vendor_tick = SYSTEM_TICK | 1;
        queue_push(&queue0, raw, sizeof(*p));
    }
}

void usb_callback(u8 active, u32 unused, u16 value)
{
    if (!active) {
        control_count = 0;
        control_index = 0;
    } else if (control_count < 64) {
        u16 pos = control_index;
        for (int i = 0; i < 8; i++)
            control_data[pos++] = USB_CTRL_DATA;
        control_index = pos;
        control_count += 8;
        if (control_count == VENDOR_SIZE) {
            control_index = 0;
            control_count = 0;
            handle_vendor(control_data, value);
        }
    }
}

void flush_vendor(void)
{
    if (vendor_tick && SYSTEM_TICK - vendor_tick > TICKS_US(600)) {
        u8 *item = queue_front(&queue0);
        if (!item)
            vendor_tick = 0;
        else if (send_vendor(item + 2, item[0])) {
            queue_pop(&queue0);
            vendor_tick = 0;
        }
    }
}

void service_vendor(void)
{
    if (vendor_active == 1 && SYSTEM_TICK - session_tick > TICKS_MS(120000))
        reply_and_restart(13);
    flush_vendor();
}
