/* Vendor USB requests and the firmware update protocol. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "storage.h"

/* EP4 slots contain raw vendor frames, without a Command header. */
static u8 usb_tx_pool[4][80];
static Queue usb_tx_queue = QUEUE_INIT(usb_tx_pool);
static VendorFrame usb_ep0_rx_buffer;
static u16 vendor_offset, usb_rx_length;
static u32 vendor_send_time;

static u32 session_tick, image_slot, image_file_size, ota_offset;
static u16 update_transfer_index;
static u8 usb_ota_running, ota_failure;

STATIC_ASSERT(vendor_slot, sizeof(VendorFrame) < sizeof usb_tx_pool[0]);

enum { VENDOR_RETRY_US = 600, UPDATE_TIMEOUT_US = 120 * 1000000 };
enum { REPLY_INTERVAL_US = 50 * 1000, REPLY_ATTEMPTS = 20 };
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
    u8 done = 0, attempts = 0;
    int result = 0;
    for (;;) {
        poll_usb();
        if (clock_time_exceed(tick, REPLY_INTERVAL_US)) {
            tick = clock_time();
            if (done)
                break;
            result = send_vendor(r.raw, sizeof r);
            /* The watchdog is off. Restart without the reply when the host
             * has stopped reading. */
            if (result || ++attempts == REPLY_ATTEMPTS)
                done = 1;
        }
    }
#ifdef F5_CONTROLLER
    analog_write(DEEP_ANA_REG1, 10);
#endif
    start_reboot();
    return result;
}

void read_image_crc(void)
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
}

int update_running(void)
{
    return usb_ota_running;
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

static FirstBlock update_first_block;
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
    ota_offset = 0;
    update_transfer_index = 0;
    image_file_size = 0;
    ota_failure = 0;
    flash_erase_sector(image_slot);
    wd_stop();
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

static u8 store_update_block(UpdateBlock *block)
{
    if (crc16((const u8 *)block, offsetof(UpdateBlock, crc)) != block->crc)
        return fail_update(ERR_BLOCK_CRC);

    if (block->index == 0) {
        /* Defer the boot marker until the transfer is complete. */
        memcpy(update_first_block.bytes, block->bytes, BLOCK_DATA_BYTES);
        update_transfer_index = 0;
    } else {
        if (block->index != update_transfer_index + 1)
            return fail_update(ERR_INDEX);
        update_transfer_index = block->index;
        if (block->index == 1) {
            image_file_size = read_le32(block->bytes + IMAGE_LENGTH_OFFSET % BLOCK_DATA_BYTES);
            if (image_file_size > IMAGE_MAX_SIZE)
                return fail_update(ERR_IMAGE_SIZE);
        }
        if (ota_offset >= image_file_size)
            return fail_update(ERR_IMAGE_SIZE);
        if (ota_offset % FLASH_SECTOR_SIZE == 0)
            flash_erase_sector(image_slot + ota_offset);
        flash_write_page(image_slot + ota_offset, BLOCK_DATA_BYTES, block->bytes);
    }
    ota_offset += BLOCK_DATA_BYTES;
    return 0;
}

static u8 finish_update(void)
{
    if (update_first_block.marker != IMAGE_MARKER)
        return fail_update(ERR_MARKER);
    unsigned blocks = (image_file_size + BLOCK_DATA_BYTES - 1) / BLOCK_DATA_BYTES;
    if (blocks != update_transfer_index + 1u)
        return fail_update(ERR_IMAGE_SIZE);
    if (write_first_block()) {
        flash_erase_sector(image_slot);
        return fail_update(ERR_HEADER_READBACK);
    }
    if (check_image_crc(~0u, image_slot)) {
        flash_erase_sector(image_slot);
        return fail_update(ERR_IMAGE_CRC);
    }

    /* Invalidate the running slot only after verifying the new image. */
    const u32 old_marker = IMAGE_SLOT_SIZE - image_slot + IMAGE_MARKER_OFFSET;
#ifdef F5_DONGLE
    const u32 new_marker = image_slot + IMAGE_MARKER_OFFSET;
    u32 current = 0;
    flash_read_page(new_marker, sizeof current, (u8 *)&current);
    if (current != IMAGE_MARKER)
        return fail_update(ERR_HEADER_READBACK);
#endif
    u32 cleared = 0;
    flash_write_page(old_marker, sizeof cleared, (u8 *)&cleared);
#ifdef F5_DONGLE
    u32 previous = 0;
    flash_read_page(old_marker, sizeof previous, (u8 *)&previous);
    flash_read_page(new_marker, sizeof current, (u8 *)&current);
    if (previous == IMAGE_MARKER || current != IMAGE_MARKER)
        return fail_update(ERR_HEADER_READBACK);
#endif
    reply_and_restart(0);
    return 0;
}

u8 update_request(VendorFrame *m)
{
    /* BEGIN and END use the same field as the data block index. */
    u16 index = m->blocks[0].index;
    if (index == UPDATE_BEGIN && m->length == sizeof index) {
        begin_update();
        return 0;
    }
    if (ota_failure)
        return ota_failure;
    if (index == UPDATE_END && m->length == 6)
        return finish_update();
    if (m->length > sizeof m->blocks || m->length % sizeof(UpdateBlock))
        return fail_update(ERR_LENGTH);

    unsigned count = m->length / sizeof(UpdateBlock);
    for (unsigned i = 0; i < count; ++i)
        if (store_update_block(&m->blocks[i]))
            return ota_failure;
    return 0;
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
