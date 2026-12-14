/* Vendor USB requests and the firmware update protocol. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "storage.h"

enum {
    VENDOR_REPORT_ID = 5,
    VENDOR_INFO = 1,
    VENDOR_UPDATE = 2,
    UPDATE_BEGIN = 0xff01,
    UPDATE_END = 0xff02
};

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

int reply_and_restart(u8 status)
{
    u32 tick = clock_time();

    VendorFrame r;
    r.id = VENDOR_REPORT_ID;
    r.command = VENDOR_UPDATE;
    r.length = 3;
    r.bytes[0] = 6;
    r.bytes[1] = 255;
    r.bytes[2] = status;
    /* Stock initializes only the first seven bytes of the 64-byte reply. */
    u8 done = 0;
    int result = 0;
    for (;;) {
        poll_usb();
        if (clock_time_exceed(tick, 50 * 1000)) {
            tick = clock_time();
            if (done)
                break;
            result = send_vendor(r.raw, sizeof r);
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
    irq_disable();
    u32 marker = 0;
    flash_read_page(IMAGE_MARKER_OFFSET, sizeof marker, (u8 *)&marker);
    if (marker == IMAGE_MARKER)
        image_slot = IMAGE_SLOT_SIZE;
    u32 size = 0;
    flash_read_page(IMAGE_SLOT_SIZE + IMAGE_LENGTH_OFFSET - image_slot, sizeof size, (u8 *)&size);
    flash_read_page(size + IMAGE_SLOT_SIZE - sizeof device_info.image_crc - image_slot,
                    sizeof device_info.image_crc, (u8 *)&device_info.image_crc);
    return 1;
}

void reset_usb_queue(void)
{
    queue_reset(&usb_tx_queue);
}

/* Block payloads start two bytes into each block. */
static inline u32 read_le32(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

u8 update_request(VendorFrame *m)
{
    /* BEGIN and END share the first two bytes with the block index. */
    u8 *wire = (u8 *)m->blocks;
    u32 index = wire[0];
    index |= (u32)wire[1] << 8;
    if (index == UPDATE_BEGIN && m->length == 2) {
        session_tick = clock_time();
        usb_ota_running = 1;
        reset_usb_queue();
        wd_stop();
        ota_word = 0;
        ota_offset = 0;
        ota_index = 0;
        image_file_size = 0;
        ota_failure = 0;
        flash_erase_sector(image_slot);
        wd_stop();
        update_enabled = 1;
        session_tick = clock_time();
        usb_ota_running = 1;
    } else if (!ota_failure) {
        if (index == UPDATE_END && m->length == 6) {
            if (update_first_block.words[2] != IMAGE_MARKER)
                return ota_failure = ERR_MARKER;
            if (!(image_file_size & (BLOCK_DATA_BYTES - 1))) {
                if ((ota_index + 1) * BLOCK_DATA_BYTES != (int)image_file_size)
                    return ota_failure = ERR_IMAGE_SIZE;
            } else if ((image_file_size & ~(u32)(BLOCK_DATA_BYTES - 1)) !=
                       ota_index * BLOCK_DATA_BYTES)
                return ota_failure = ERR_IMAGE_SIZE;
            u8 check[BLOCK_DATA_BYTES];
            flash_write_page(image_slot, BLOCK_DATA_BYTES, update_first_block.bytes);
            flash_read_page(image_slot, BLOCK_DATA_BYTES, check);
            if (memcmp(check, update_first_block.bytes, BLOCK_DATA_BYTES)) {
                flash_erase_sector(image_slot);
                return ota_failure = ERR_HEADER_READBACK;
            }
            u32 cleared_marker = 0;
            if (!check_image_crc(~0u, image_slot)) {
                flash_write_page(IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET - image_slot,
                                 sizeof cleared_marker, (u8 *)&cleared_marker);
                reply_and_restart(0);
            } else {
                flash_erase_sector(image_slot);
                return ota_failure = ERR_IMAGE_CRC;
            }
        } else {
            const u16 length = m->length;
            if (length % BLOCK_WIRE_BYTES)
                return ota_failure = ERR_LENGTH;

            u8 count = length / BLOCK_WIRE_BYTES;

            for (u8 i = 0; i < count; i++) {
                UpdateBlock *cur = (UpdateBlock *)wire + i;
                if (crc16((const u8 *)cur, BLOCK_CRC_OFFSET) == cur->crc) {
                    if (!cur->index) {
                        memcpy(update_first_block.bytes, cur->bytes, BLOCK_DATA_BYTES);
                        ota_index = 0;
                    } else {
                        if (ota_index + 1 != cur->index)
                            return ota_failure = ERR_INDEX;
                        ota_index = cur->index;
                        if (ota_index == 1) {
                            image_file_size =
                                read_le32(cur->bytes + (IMAGE_LENGTH_OFFSET % BLOCK_DATA_BYTES));
                            if (image_file_size > IMAGE_SLOT_SIZE) {
                                return ota_failure = ERR_IMAGE_SIZE;
                            }
                        }
                        if (ota_offset > image_file_size) {
                            return ota_failure = ERR_IMAGE_SIZE;
                        }
                        if (!ota_failure) {
                            if (!(ota_offset & (FLASH_SECTOR_SIZE - 1)))
                                flash_erase_sector(image_slot + ota_offset);
                            flash_write_page(image_slot + ota_offset, BLOCK_DATA_BYTES, cur->bytes);
                        }
                    }
                    ota_offset += BLOCK_DATA_BYTES;
                } else {
                    return ota_failure = ERR_BLOCK_CRC;
                }
            }
        }
    }
    return ota_failure;
}

void handle_vendor(VendorFrame *p, u16 n)
{
    if (n > sizeof(ep0_report_buffer))
        return;
    /* TC32 GCC 4.5 folds the bounds to a single comparison in this order. */
    if (n < sizeof(*p) || p->id > VENDOR_REPORT_ID || p->id < VENDOR_REPORT_ID)
        return;
    if (p->command == VENDOR_INFO) {
        if (!p->length) {
            p->length = sizeof device_info;
            memcpy(p->bytes, &device_info.signature, sizeof device_info.signature);
            memcpy(p->bytes + sizeof device_info.signature, &device_info.image_crc,
                   sizeof device_info.image_crc);
        }
    } else if (p->command == VENDOR_UPDATE) {
        u8 result = update_request(p);
        if (result)
            reply_and_restart(result);
    }
    if (!send_vendor(p->raw, sizeof(*p))) {
        vendor_send_time = clock_time() | 1;
        queue_push(&usb_tx_queue, p->raw, sizeof(*p));
    }
}

void usb_callback(u8 active, u32 unused, u16 value)
{
    if (!active) {
        usb_rx_length = 0;
        vendor_offset = 0;
    } else if (usb_rx_length < VENDOR_SIZE) {
        u16 pos = vendor_offset;
        for (int i = 0; i < EP_CONTROL_SIZE; i++)
            ep0_report_buffer.raw[pos++] = usbhw_read_ctrl_ep_data();
        vendor_offset = pos;
        usb_rx_length += EP_CONTROL_SIZE;
        if (usb_rx_length == VENDOR_SIZE) {
            vendor_offset = 0;
            usb_rx_length = 0;
            handle_vendor(&ep0_report_buffer, value);
        }
    }
}

void flush_vendor(void)
{
    if (vendor_send_time && clock_time_exceed(vendor_send_time, 600)) {
        u8 *item = queue_front(&usb_tx_queue);
        if (!item)
            vendor_send_time = 0;
        else if (send_vendor(item + 2, item[0])) {
            queue_pop(&usb_tx_queue);
            vendor_send_time = 0;
        }
    }
}

void service_vendor(void)
{
    if (usb_ota_running == 1 && clock_time_exceed(session_tick, 120 * 1000000))
        reply_and_restart(13);
    flush_vendor();
}
