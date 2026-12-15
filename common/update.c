/* Vendor USB requests and the firmware update protocol. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "storage.h"

STATIC_ASSERT(vendor_slot, sizeof(VendorFrame) < sizeof usb_tx_pool[0]);

enum { VENDOR_RETRY_US = 600, UPDATE_TIMEOUT_US = 120 * 1000000 };
enum { VENDOR_INFO = 1, VENDOR_UPDATE = 2, UPDATE_BEGIN = 0xff01, UPDATE_END = 0xff02 };

/* Status codes returned to the host. */
enum {
    ERR_INDEX = 1,
    ERR_BLOCK_CRC = 3,
    ERR_HEADER_READBACK = 4,
    ERR_IMAGE_CRC = 7,
    ERR_LENGTH = 9,
    ERR_MARKER = 10,
    ERR_IMAGE_SIZE = 11,
    ERR_TIMEOUT = 13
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
#ifdef F5_DONGLE
    analog_write(DEEP_ANA_REG1, 10);
#endif
    /* Only the first seven bytes of the reply are initialized. */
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
#ifdef F5_CONTROLLER
    analog_write(DEEP_ANA_REG1, 10);
#endif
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

/* The first block contains the boot marker at byte 8. */
typedef union {
    u8 bytes[BLOCK_DATA_BYTES];
    struct {
        u8 prefix[8];
        u32 marker;
    };
} FirstBlock;

static FirstBlock update_first_block = {{0}};
STATIC_ASSERT(image_marker, sizeof(FirstBlock) == BLOCK_DATA_BYTES &&
                                offsetof(FirstBlock, marker) == IMAGE_MARKER_OFFSET);

/* A block starts with its index. Its data can be unaligned. */
static u32 read_le32(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void begin_update(void)
{
    session_tick = clock_time();
    usb_ota_running = 1;
    reset_usb_queue();
    wd_stop();
    ota_word = 0;
    ota_offset = 0;
    update_transfer_index = 0;
    image_file_size = 0;
    ota_failure = 0;
    flash_erase_sector(image_slot);
    wd_stop();
    update_enabled = 1;
    session_tick = clock_time();
    usb_ota_running = 1;
}

static u8 fail_update(u8 code)
{
    ota_failure = code;
    return ota_failure;
}

/* Commit block zero only after all other blocks have arrived. */
static int write_first_block(void)
{
    u8 check[BLOCK_DATA_BYTES];
    flash_write_page(image_slot, BLOCK_DATA_BYTES, update_first_block.bytes);
    flash_read_page(image_slot, BLOCK_DATA_BYTES, check);
    return memcmp(check, update_first_block.bytes, BLOCK_DATA_BYTES);
}

static void store_update_block(UpdateBlock *cur)
{
    if (!ota_failure) {
        if (ota_offset % FLASH_SECTOR_SIZE == 0)
            flash_erase_sector(image_slot + ota_offset);
        flash_write_page(image_slot + ota_offset, BLOCK_DATA_BYTES, cur->bytes);
    }
}

static int valid_block(const UpdateBlock *cur)
{
    return crc16((const u8 *)cur, offsetof(UpdateBlock, crc)) == cur->crc;
}

u8 update_request(VendorFrame *m)
{
    /* BEGIN and END use the same field as the data block index. */
    UpdateBlock *blocks = (UpdateBlock *)m->bytes;
    const u16 index = blocks[0].index;

    if (index == UPDATE_BEGIN && m->length == sizeof index) {
        begin_update();
    } else if (!ota_failure) {
        if (index == UPDATE_END && m->length == 6) {
            if (update_first_block.marker != IMAGE_MARKER)
                return fail_update(ERR_MARKER);
            if (image_file_size % BLOCK_DATA_BYTES == 0) {
                if ((update_transfer_index + 1) * BLOCK_DATA_BYTES != (int)image_file_size)
                    return fail_update(ERR_IMAGE_SIZE);
            } else if ((image_file_size & ~(BLOCK_DATA_BYTES - 1u)) != update_transfer_index * BLOCK_DATA_BYTES)
                return fail_update(ERR_IMAGE_SIZE);
            if (write_first_block() != 0) {
                flash_erase_sector(image_slot);
                return fail_update(ERR_HEADER_READBACK);
            }
            u32 cleared_marker = 0;
            if (!check_image_crc(~0u, image_slot)) {
#ifdef F5_DONGLE
                u32 current = 0;
                flash_read_page(image_slot + IMAGE_MARKER_OFFSET, sizeof current, (u8 *)&current);
                if (current != IMAGE_MARKER)
                    return fail_update(ERR_HEADER_READBACK);
#endif
                flash_write_page(IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET - image_slot,
                                 sizeof cleared_marker, (u8 *)&cleared_marker);
#ifdef F5_DONGLE
                u32 previous = 0;
                flash_read_page(IMAGE_SLOT_SIZE + IMAGE_MARKER_OFFSET - image_slot,
                                sizeof previous, (u8 *)&previous);
                flash_read_page(image_slot + IMAGE_MARKER_OFFSET, sizeof current, (u8 *)&current);
                if (previous == IMAGE_MARKER || current != IMAGE_MARKER)
                    return fail_update(ERR_HEADER_READBACK);
#endif
                reply_and_restart(0);
            } else {
                flash_erase_sector(image_slot);
                return fail_update(ERR_IMAGE_CRC);
            }
        } else {
            const u16 length = m->length;
            if (length % sizeof *blocks)
                return fail_update(ERR_LENGTH);

            const u8 count = length / sizeof *blocks;
            for (u8 i = 0; i < count; i++) {
                UpdateBlock *cur = &blocks[i];
                if (valid_block(cur)) {
                    if (!cur->index) {
                        memcpy(update_first_block.bytes, cur->bytes, BLOCK_DATA_BYTES);
                        update_transfer_index = 0;
                    } else {
                        if (update_transfer_index + 1 != cur->index)
                            return fail_update(ERR_INDEX);
                        update_transfer_index = cur->index;
                        if (cur->index == 1) {
                            image_file_size =
                                read_le32(cur->bytes + (IMAGE_LENGTH_OFFSET % BLOCK_DATA_BYTES));
                            if (image_file_size > IMAGE_SLOT_SIZE)
                                return fail_update(ERR_IMAGE_SIZE);
                        }
                        if (ota_offset > image_file_size)
                            return fail_update(ERR_IMAGE_SIZE);
                        store_update_block(cur);
                    }
                    ota_offset += BLOCK_DATA_BYTES;
                } else {
                    return fail_update(ERR_BLOCK_CRC);
                }
            }
        }
    }
    return ota_failure;
}

void handle_vendor(VendorFrame *p, u16 n)
{
    const u8 id = p->id;
    if (n != sizeof *p || id != VENDOR_REPORT_ID)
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

    if (!send_vendor(p->raw, sizeof *p)) {
        vendor_send_time = clock_time() | 1;
        queue_push(&usb_tx_queue, p->raw, sizeof *p);
    }
}

void usb_callback(u8 data, u32 report_id, u16 length)
{
    (void)report_id;
    if (!data) {
        usb_rx_length = 0;
        vendor_offset = 0;
    } else if (usb_rx_length < VENDOR_SIZE) {
        u16 pos = vendor_offset;
        for (int i = 0; i < EP_CONTROL_SIZE; i++)
            usb_ep0_rx_buffer.raw[pos++] = usbhw_read_ctrl_ep_data();
        vendor_offset = pos;
        usb_rx_length += EP_CONTROL_SIZE;
        if (usb_rx_length == VENDOR_SIZE) {
            vendor_offset = 0;
            usb_rx_length = 0;
            handle_vendor(&usb_ep0_rx_buffer, length);
        }
    }
}

void flush_vendor(void)
{
    if (vendor_send_time && clock_time_exceed(vendor_send_time, VENDOR_RETRY_US)) {
        /* Stock retries raw frames as length-prefixed records. ID 5 sends
         * five bytes starting at the length field, then disarms the timer. */
        const u8 *frame = queue_front(&usb_tx_queue);
        if (!frame)
            vendor_send_time = 0;
        else if (send_vendor(frame + offsetof(VendorFrame, length), frame[offsetof(VendorFrame, id)])) {
            queue_pop(&usb_tx_queue);
            vendor_send_time = 0;
        }
    }
}

void service_vendor(void)
{
    if (usb_ota_running == 1 && clock_time_exceed(session_tick, UPDATE_TIMEOUT_US))
        reply_and_restart(ERR_TIMEOUT);
    flush_vendor();
}
