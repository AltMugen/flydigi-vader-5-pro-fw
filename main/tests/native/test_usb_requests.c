/* The loader's USB device from the packets on endpoint 0 down to the flash:
 * how control transfers start, split, end and stall, and what the feature
 * reports of an update do when they are right, short, long, cut off, repeated
 * or out of place. The test is the host. usb_board.c holds the registers, the
 * packet memory and the flash. */
#include "base/util.h"
#include "driver/reset.h"
#include "usb/control.h"
#include "usb/descriptors.h"
#include "usb/device.h"
#include "usb/features.h"
#include "usb/hid.h"
#include "usb/io.h"
#include "usb/power.h"
#include "usb/regions.h"
#include <stm32f10x.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The restart in driver/reset.c. The controller does not come back from it. */
static unsigned restarts;

void board_reset(void)
{
    ++restarts;
}

/* usb_board.c */
void board_start(void);
uint8_t *flash_at(uint32_t address);
uint8_t *flash_expected(uint32_t address);
void flash_check(const char *calls);
void flash_fail_after(int operations);
void expected_failure(const char *defect, void (*test)(void));

enum {
    PACKET = 64,
    PAGE = 0x1000,
    SLOT = 0x08040000,
    SLOT_SIZE = 0x40000,
    RECORD = 0x08004000,
    /* Image bytes in one report. */
    CHUNK = 60,
    /* What the flasher sends and asks for, whatever the report. */
    REPORT = 63,
    TO_DEVICE = 0,
    TO_INTERFACE = USB_INTERFACE,
    TO_ENDPOINT = USB_ENDPOINT,
    FROM_DEVICE = USB_IN,
    FROM_INTERFACE = USB_IN | USB_INTERFACE,
    FROM_ENDPOINT = USB_IN | USB_ENDPOINT,
    CLASS_OUT = USB_CLASS | USB_INTERFACE,
    CLASS_IN = USB_IN | USB_CLASS | USB_INTERFACE,
    /* A request of no class, answered by the stand-in below. */
    VENDOR_IN = 0xc0,
    /* What control_read() returns for a request that stalled. */
    STALLED = -1,
};

/* The parts of power.c and device.c that the class driver starts. */
UsbResult usb_power_on(void)
{
    return USB_OK;
}

void usb_enable_interrupts(void) {}

/* A class driver whose response can have any length. */
static struct {
    uint16_t length;
    UsbResult result;
    uint8_t data[4 * PACKET];
} vendor;

static uint8_t *vendor_data(uint16_t size)
{
    if (!size) {
        usb_set_length(vendor.length);
        return NULL;
    }
    return vendor.data + usb_device()->transfer.offset;
}

UsbResult __real_hid_data_setup(uint8_t request);
UsbResult __wrap_hid_data_setup(uint8_t request);

UsbResult __wrap_hid_data_setup(uint8_t request)
{
    if (usb_device()->request_type != VENDOR_IN)
        return __real_hid_data_setup(request);
    if (vendor.result == USB_OK)
        usb_start_copy(vendor_data);
    return vendor.result;
}

/* The host's side of endpoint 0. */

static uint16_t tx_status(void)
{
    return endpoint_status(0, true);
}

static uint16_t rx_status(void)
{
    return endpoint_status(0, false);
}

static bool stalled(void)
{
    return tx_status() == EP_TX_STALL && rx_status() == EP_RX_STALL;
}

/* Completes a packet as the controller does: the direction goes to NAK, both
 * after a SETUP, and the flags say what came. */
static void complete(uint16_t flags)
{
    uint16_t status = USB_EP(0) & (EP_RX_STATUS | EP_TX_STATUS);
    if (flags & (EP_SETUP | EP_RX_DONE))
        status = (status & ~EP_RX_STATUS) | EP_RX_NAK;
    if (flags & (EP_SETUP | EP_TX_DONE))
        status = (status & ~EP_TX_STATUS) | EP_TX_NAK;
    USB_EP(0) = EP_CONTROL | status | flags;
    assert(usb_control_packet(!(flags & EP_TX_DONE)));
}

static volatile uint16_t *packet_memory(uint16_t address)
{
    return (volatile uint16_t *)(uintptr_t)(USB_PMA + 2 * address);
}

static void put_packet(const uint8_t *data, unsigned size)
{
    volatile uint16_t *to = packet_memory(usb_rx_address(0));
    for (unsigned i = 0; i < size; i += 2)
        to[i] = data[i] | (i + 1 < size ? data[i + 1] << 8 : 0);
}

/* Returns whether the device took the request, as far as SETUP decides it. */
static bool setup(uint8_t type, uint8_t request, uint16_t value, uint16_t index, uint16_t length)
{
    const uint8_t packet[8] = {type,  request,    value,  value >> 8,
                               index, index >> 8, length, length >> 8};
    put_packet(packet, sizeof packet);
    complete(EP_SETUP | EP_RX_DONE);
    return !stalled();
}

/* Takes a packet from the device and returns its size, or STALLED when the
 * device has none armed. */
static int in(uint8_t *data)
{
    if (tx_status() != EP_TX_VALID)
        return STALLED;
    unsigned size = *packet_field(0, 2) & 0x3ff;
    const volatile uint16_t *from = packet_memory(usb_tx_address(0));
    assert(size <= PACKET);
    for (unsigned i = 0; i < size; ++i)
        data[i] = from[i & ~1u] >> (i & 1 ? 8 : 0);
    complete(EP_TX_DONE);
    return size;
}

/* Returns whether the device was ready for the packet. */
static bool out(const uint8_t *data, unsigned size)
{
    if (rx_status() != EP_RX_VALID)
        return false;
    put_packet(data, size);
    complete(EP_RX_DONE);
    return true;
}

/* The sizes of the data packets of the last control_read(). */
static struct {
    int size[8];
    unsigned count;
} packets;

/* A whole transfer to the host: it ends with a short packet or with the
 * number of bytes asked for, and the host acknowledges it. */
static int control_read(uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                        uint16_t length, uint8_t *data)
{
    int total = 0, size;
    packets.count = 0;
    if (!setup(type, request, value, index, length))
        return STALLED;
    do {
        size = in(data + total);
        assert(size != STALLED && packets.count < ARRAY_SIZE(packets.size));
        packets.size[packets.count++] = size;
        total += size;
    } while (size == PACKET && total < length);
    assert(total <= length);
    assert(out(NULL, 0));
    assert(tx_status() == EP_TX_STALL && rx_status() == EP_RX_NAK);
    return total;
}

/* The status stage of a request that carries data to the device or none. */
static bool finish(void)
{
    if (in(NULL) != 0)
        return false;
    assert(tx_status() == EP_TX_STALL && rx_status() == EP_RX_NAK);
    return true;
}

static bool command(uint8_t type, uint8_t request, uint16_t value, uint16_t index)
{
    return setup(type, request, value, index, 0) && finish();
}

/* Sends a feature report under the ID that wValue names. */
static bool send_as(uint8_t id, const uint8_t *report, uint16_t length)
{
    if (!setup(CLASS_OUT, SET_REPORT, 0x300 | id, 0, length))
        return false;
    for (unsigned sent = 0; sent < length; sent += PACKET)
        assert(out(report + sent, length - sent < PACKET ? length - sent : PACKET));
    return finish();
}

static void send(uint8_t id, const void *body, unsigned size)
{
    uint8_t report[REPORT] = {id};
    memcpy(report + 1, body, size);
    assert(send_as(id, report, sizeof report));
}

static void send_position(uint32_t offset)
{
    const uint32_t body[2] = {offset, 0};
    send(1, body, sizeof body);
}

static void send_erase(uint32_t size)
{
    send(4, &size, sizeof size);
}

/* The size is the one the report names. The chunk is always whole. */
static void send_chunk(uint16_t size, const uint8_t chunk[CHUNK])
{
    uint8_t body[CHUNK_SIZE];
    memcpy(body, &size, sizeof size);
    memcpy(body + 2, chunk, CHUNK);
    send(2, body, sizeof body);
}

static const uint8_t *get(uint8_t id)
{
    static uint8_t report[REPORT];
    assert(control_read(CLASS_IN, GET_REPORT, 0x300 | id, 0, REPORT, report) == REPORT);
    return report + 1;
}

static uint32_t position(void)
{
    uint32_t body[2];
    memcpy(body, get(1), sizeof body);
    assert(!body[1]);
    return body[0];
}

/* A reset of the bus, as after plugging in. It clears the endpoint register.
 * Memory does not keep the STAT field of one direction when the other is
 * written, so the wanted state is put there at the end. */
static void bus_reset(void)
{
    USB_EP(0) = 0;
    hid_properties.reset();
    USB_EP(0) = EP_CONTROL | EP_RX_VALID | EP_TX_NAK;
    assert((USB_ADDRESS & 0xff) == USB_ENABLED);
}

/* A host reads a descriptor first, but the loader does not depend on it. */
static void check_first_report(void)
{
    uint8_t report[9] = {1, 0x40};
    assert(send_as(1, report, sizeof report));
    assert(position() == 0x40);
    puts("A report before any response passed");
}

static void check_address(void)
{
    static const struct {
        uint16_t value, index;
    } bad[] = {{128, 0}, {255, 0}, {0x100, 0}, {0x105, 0}, {5, 1}, {5, 0x100}};

    for (unsigned i = 0; i < ARRAY_SIZE(bad); ++i) {
        assert(!setup(TO_DEVICE, USB_SET_ADDRESS, bad[i].value, bad[i].index, 0));
        assert(USB_ADDRESS == USB_ENABLED);
    }
    assert(!setup(TO_DEVICE, USB_SET_ADDRESS, 5, 0, 1));
    assert(!setup(TO_INTERFACE, USB_SET_ADDRESS, 5, 0, 0));

    /* The device answers at the old address until the status packet is out. */
    static const uint8_t good[] = {5, 127, 0};
    for (unsigned i = 0; i < ARRAY_SIZE(good); ++i) {
        uint32_t before = USB_ADDRESS;
        assert(setup(TO_DEVICE, USB_SET_ADDRESS, good[i], 0, 0));
        assert(USB_ADDRESS == before);
        assert(finish());
        assert(USB_ADDRESS == (USB_ENABLED | good[i]));
    }

    /* Another SETUP before the status packet drops the address. */
    uint8_t data[PACKET];
    assert(setup(TO_DEVICE, USB_SET_ADDRESS, 9, 0, 0));
    assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x100, 0, 18, data) == 18);
    assert(USB_ADDRESS == USB_ENABLED);

    /* A configured device keeps its address. */
    assert(command(TO_DEVICE, USB_SET_CONFIGURATION, 1, 0));
    assert(!setup(TO_DEVICE, USB_SET_ADDRESS, 5, 0, 0));
    bus_reset();
    puts("SET_ADDRESS passed");
}

static void check_configuration(void)
{
    uint8_t data[PACKET];
    assert(!setup(TO_DEVICE, USB_SET_CONFIGURATION, 2, 0, 0));
    assert(!setup(TO_DEVICE, USB_SET_CONFIGURATION, 0x101, 0, 0));
    assert(!setup(TO_DEVICE, USB_SET_CONFIGURATION, 1, 1, 0));
    assert(control_read(FROM_DEVICE, USB_GET_CONFIGURATION, 0, 0, 1, data) == 1 && data[0] == 0);
    /* An interface answers once the device is configured. */
    assert(!setup(TO_INTERFACE, USB_SET_INTERFACE, 0, 0, 0));
    assert(!setup(FROM_INTERFACE, USB_GET_INTERFACE, 0, 0, 1));
    assert(!setup(FROM_INTERFACE, USB_GET_STATUS, 0, 0, 2));

    assert(command(TO_DEVICE, USB_SET_CONFIGURATION, 1, 0));
    assert(control_read(FROM_DEVICE, USB_GET_CONFIGURATION, 0, 0, 1, data) == 1 && data[0] == 1);
    assert(control_read(FROM_DEVICE, USB_GET_CONFIGURATION, 0, 0, 9, data) == 1);
    assert(command(TO_INTERFACE, USB_SET_INTERFACE, 0, 0));
    assert(!setup(TO_INTERFACE, USB_SET_INTERFACE, 1, 0, 0));
    assert(!setup(TO_INTERFACE, USB_SET_INTERFACE, 0, 1, 0));
    assert(control_read(FROM_INTERFACE, USB_GET_INTERFACE, 0, 0, 1, data) == 1 && data[0] == 0);
    assert(!setup(FROM_INTERFACE, USB_GET_INTERFACE, 0, 0, 2));
    assert(!setup(FROM_INTERFACE, USB_GET_INTERFACE, 0, 1, 1));

    /* Bit 0 says that the device is self-powered. */
    assert(control_read(FROM_DEVICE, USB_GET_STATUS, 0, 0, 2, data) == 2 && data[0] == 1);
    assert(control_read(FROM_INTERFACE, USB_GET_STATUS, 0, 0, 2, data) == 2 && data[0] == 0);
    for (unsigned length = 0; length < 5; ++length)
        assert(setup(FROM_DEVICE, USB_GET_STATUS, 0, 0, length) == (length == 2));
    assert(!setup(FROM_DEVICE, USB_GET_STATUS, 1, 0, 2));
    assert(!setup(FROM_DEVICE, USB_GET_STATUS, 0, 1, 2));
    assert(!setup(FROM_ENDPOINT, USB_GET_STATUS, 0, 1, 2));

    /* The device can only clear a wakeup that the host has set. */
    assert(!setup(TO_DEVICE, USB_CLEAR_FEATURE, 1, 0, 0));
    assert(!setup(TO_DEVICE, USB_SET_FEATURE, 2, 0, 0));
    assert(!setup(TO_DEVICE, USB_SET_FEATURE, 1, 1, 0));
    assert(command(TO_DEVICE, USB_SET_FEATURE, 1, 0));
    assert(control_read(FROM_DEVICE, USB_GET_STATUS, 0, 0, 2, data) == 2 && data[0] == 3);
    assert(command(TO_DEVICE, USB_CLEAR_FEATURE, 1, 0));
    assert(control_read(FROM_DEVICE, USB_GET_STATUS, 0, 0, 2, data) == 2 && data[0] == 1);
    bus_reset();
    puts("Configuration, status and features of the device passed");
}

/* Whatever is refused stalls both directions, and the next request works. */
static void check_unsupported(void)
{
    uint8_t data[PACKET];
    for (unsigned request = 0; request < 256; ++request) {
        for (unsigned length = 0; length < 2; ++length) {
            /* Reserved recipients and vendor requests. */
            assert(!setup(0x03, request, 0, 0, length));
            assert(!setup(0x40, request, 0, 0, length));
            assert(!setup(0x41, request, 0, 0, length));
            assert(!setup(0x83, request, 0, 0, length));
        }
        if (request > USB_SET_INTERFACE) {
            assert(!setup(TO_DEVICE, request, 0, 0, 0));
            assert(!setup(FROM_DEVICE, request, 0, 0, 8));
            assert(!setup(FROM_INTERFACE, request, 0, 0, 8));
            assert(!setup(TO_ENDPOINT, request, 0, 0, 0));
        }
    }
    static const uint16_t descriptors[] = {0x000, 0x400, 0x600, 0x700, 0xff00};
    for (unsigned i = 0; i < ARRAY_SIZE(descriptors); ++i) {
        assert(!setup(FROM_DEVICE, USB_GET_DESCRIPTOR, descriptors[i], 0, 64));
        assert(!setup(FROM_INTERFACE, USB_GET_DESCRIPTOR, descriptors[i], 0, 64));
    }
    assert(!setup(TO_DEVICE, USB_SET_DESCRIPTOR, 0x100, 0, 18));

    /* Packets that belong to no transfer. */
    assert(!out(NULL, 0) && in(data) == STALLED);
    complete(EP_RX_DONE);
    assert(stalled());
    complete(EP_TX_DONE);
    assert(stalled());
    assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x100, 0, 18, data) == 18);
    puts("Unsupported requests passed");
}

/* A response stops at the length the host asked for. One that is shorter and
 * ends on a packet boundary is closed with an empty packet. */
static void check_response_sizes(void)
{
    static const struct {
        uint16_t length, asked;
        int packets[4];
        unsigned count;
    } cases[] = {
        {2, 1, {1}, 1},
        {2, 2, {2}, 1},
        {2, 255, {2}, 1},
        {62, 64, {62}, 1},
        {64, 63, {63}, 1},
        {64, 64, {64}, 1},
        {64, 65, {64, 0}, 2},
        {64, 0xffff, {64, 0}, 2},
        {66, 64, {64}, 1},
        {66, 65, {64, 1}, 2},
        {66, 66, {64, 2}, 2},
        {128, 128, {64, 64}, 2},
        {128, 129, {64, 64, 0}, 3},
        {128, 64, {64}, 1},
        {130, 255, {64, 64, 2}, 3},
        {256, 200, {64, 64, 64, 8}, 4},
    };
    uint8_t data[sizeof vendor.data];

    for (unsigned i = 0; i < sizeof vendor.data; ++i)
        vendor.data[i] = 3 * i + 1;
    vendor.result = USB_OK;
    for (unsigned i = 0; i < ARRAY_SIZE(cases); ++i) {
        int size = cases[i].length < cases[i].asked ? cases[i].length : cases[i].asked;
        vendor.length = cases[i].length;
        assert(control_read(VENDOR_IN, 1, 0, 0, cases[i].asked, data) == size);
        assert(!memcmp(data, vendor.data, size));
        assert(packets.count == cases[i].count);
        for (unsigned j = 0; j < packets.count; ++j)
            assert(packets.size[j] == cases[i].packets[j]);
    }

    /* A request for nothing has no data stage, and nothing carries it out. */
    assert(!setup(VENDOR_IN, 1, 0, 0, 0));
    vendor.length = 0;
    assert(!setup(VENDOR_IN, 1, 0, 0, 64));

    /* The host can leave a response early and start over. */
    vendor.length = 130;
    assert(setup(VENDOR_IN, 1, 0, 0, 130) && in(data) == PACKET);
    assert(control_read(VENDOR_IN, 1, 0, 0, 130, data) == 130 && !memcmp(data, vendor.data, 130));
    /* The empty packet that the one before would have ended with is not owed by
     * the next, which ends inside a packet or at the length asked for. */
    static const uint16_t after[][2] = {{PACKET + 2, 255}, {PACKET, PACKET}, {130, 2 * PACKET}};
    for (unsigned i = 0; i < ARRAY_SIZE(after); ++i) {
        vendor.length = PACKET;
        assert(setup(VENDOR_IN, 1, 0, 0, 255));
        vendor.length = after[i][0];
        assert(control_read(VENDOR_IN, 1, 0, 0, after[i][1], data) ==
               (after[i][0] < after[i][1] ? after[i][0] : after[i][1]));
    }
    vendor.length = 130;
    /* The host cannot send in the middle of one. */
    assert(setup(VENDOR_IN, 1, 0, 0, 130) && in(data) == PACKET);
    assert(out(NULL, 0) && stalled());
    puts("Response sizes and the empty last packet passed");
}

/* A deferred request keeps the endpoint at NAK. It is run again, whatever the
 * packet memory holds by then, once the class driver has an answer. */
static void check_deferred(void)
{
    uint8_t data[PACKET];
    vendor.length = 4;
    for (unsigned i = 0; i < 2; ++i) {
        if (i)
            vendor.length = UINT16_MAX;
        else
            vendor.result = USB_NOT_READY;
        assert(setup(VENDOR_IN, 1, 0, 0, 4));
        assert(tx_status() == EP_TX_NAK && rx_status() == EP_RX_NAK);
        assert(usb_device()->state == CONTROL_PAUSED);
        vendor.length = 4;
        vendor.result = USB_OK;
        assert(setup(TO_DEVICE, 0xff, 0, 0, 0));
        assert(in(data) == 4 && !memcmp(data, vendor.data, 4) && out(NULL, 0));
    }
    puts("Deferred requests passed");
}

static void check_descriptors(void)
{
    uint8_t data[2 * PACKET];
    static const uint16_t asked[] = {1, 8, 17, 18, 19, 64, 255, 0xffff};
    for (unsigned i = 0; i < ARRAY_SIZE(asked); ++i) {
        int size = asked[i] < 18 ? asked[i] : 18;
        assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x100, 0, asked[i], data) == size);
        assert(!memcmp(data, device_descriptor, size));
    }
    assert(!setup(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x100, 0, 0));
    assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x200, 0, 9, data) == 9);
    assert(!memcmp(data, config_descriptor, 9));
    /* Both of these have an odd size, and nothing is read past their end. */
    assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x200, 0, 255, data) == 27);
    assert(!memcmp(data, config_descriptor, 27));
    /* The report descriptor takes more than one packet. */
    for (int size = 102; size <= 103; ++size) {
        assert(control_read(FROM_INTERFACE, USB_GET_DESCRIPTOR, 0x2200, 0, size, data) == size);
        assert(packets.count == 2 && !memcmp(data, hid_report_descriptor, size));
    }
    for (unsigned i = 0; i < 5; ++i) {
        assert(control_read(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x300 | i, 0x409, 8, data) >= 4);
        assert(!memcmp(data, hid_strings[i].data, 4));
    }
    /* An unknown string stalls, also after a response that the host left with
     * some of it still to come. */
    static const uint8_t unknown[] = {5, 6, 0xee, 0xff};
    for (unsigned i = 0; i < ARRAY_SIZE(unknown); ++i) {
        assert(!setup(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x300 | unknown[i], 0x409, 255));
        assert(setup(FROM_INTERFACE, USB_GET_DESCRIPTOR, 0x2200, 0, 102));
        assert(!setup(FROM_DEVICE, USB_GET_DESCRIPTOR, 0x300 | unknown[i], 0x409, 255));
    }
    puts("Descriptors in parts passed");
}

/* The length of a report is checked when its SETUP arrives. */
static void check_report_lengths(void)
{
    static const uint8_t body[] = {POSITION_SIZE, CHUNK_SIZE, RECORD_SIZE, ERASE_SIZE, RESET_SIZE};
    static const uint16_t lengths[] = {0, 1, 4, 5, 8, 9, 12, 13, 62, 63, 64, 127, 128, 129, 0xffff};

    for (unsigned id = 0; id < 256; ++id) {
        bool known = id >= 1 && id <= ARRAY_SIZE(body);
        bool read = id >= 1 && id <= 3;
        for (unsigned i = 0; i < ARRAY_SIZE(lengths); ++i) {
            uint16_t length = lengths[i];
            bool fits = known && length > body[id - 1] && length <= 128;
            assert(setup(CLASS_OUT, SET_REPORT, 0x300 | id, 0, length) == fits);
            bool answered = read && length && length <= 128;
            assert(setup(CLASS_IN, GET_REPORT, 0x300 | id, 0, length) == answered);
            /* The same requests with a data stage of the other direction. */
            assert(!setup(CLASS_IN, SET_REPORT, 0x300 | id, 0, length));
            assert(!setup(CLASS_OUT, GET_REPORT, 0x300 | id, 0, length));
        }
    }
    /* The other requests of the class. */
    for (unsigned request = 0; request < 256; ++request) {
        if (request != GET_REPORT && request != SET_REPORT) {
            assert(!setup(CLASS_IN, request, 0x301, 0, REPORT));
            assert(!setup(CLASS_OUT, request, 0x301, 0, REPORT));
        }
        assert(!setup(CLASS_OUT, request, 0x301, 0, 0));
    }
    flash_check("");
    assert(!restarts);

    /* The shortest one with a position, the flasher's, and a whole packet. */
    static const uint16_t taken[] = {9, REPORT, PACKET};
    uint8_t report[PACKET] = {1};
    for (unsigned i = 0; i < ARRAY_SIZE(taken); ++i) {
        report[1] = 0x10 + i;
        assert(send_as(1, report, taken[i]));
        assert(position() == 0x10 + i);
    }

    /* A host may pad a report to more than one packet, up to the size of the
     * buffer. The rest of it lies after the first packet, in both directions. */
    static const uint16_t padded[] = {PACKET + 1, 100, 2 * PACKET - 1, 2 * PACKET};
    uint8_t sent[2 * PACKET] = {1}, reply[2 * PACKET];
    for (unsigned i = 0; i < ARRAY_SIZE(padded); ++i) {
        sent[1] = 0x20 + i;
        for (unsigned j = 9; j < sizeof sent; ++j)
            sent[j] = 7 * j + i;
        assert(send_as(1, sent, padded[i]));
        assert(control_read(CLASS_IN, GET_REPORT, 0x301, 0, padded[i], reply) == padded[i]);
        assert(!memcmp(reply, sent, padded[i]));
    }
    puts("Report lengths passed");
}

static void fill(uint8_t chunk[CHUNK], uint8_t seed)
{
    for (unsigned i = 0; i < CHUNK; ++i)
        chunk[i] = seed + 5 * i;
}

/* An update as the flasher does it: rewind, erase, write, read back, record. */
static void check_update(void)
{
    enum { CHUNKS = 150, IMAGE = CHUNKS * CHUNK };
    uint8_t chunk[CHUNK];
    send_position(0);
    send_erase(IMAGE);
    memset(flash_expected(SLOT), 0xff, 3 * PAGE);
    flash_check(" unlock erase:8040000 erase:8041000 erase:8042000 lock");
    assert(position() == 0);

    for (unsigned i = 0; i < CHUNKS; ++i) {
        fill(chunk, i);
        send_chunk(CHUNK, chunk);
        memcpy(flash_expected(SLOT + i * CHUNK), chunk, CHUNK);
        flash_check(" unlock ready program:30 lock");
        assert(position() == (i + 1) * CHUNK);
    }
    send_position(0);
    for (unsigned i = 0; i < CHUNKS; ++i) {
        const uint8_t *reply = get(2);
        fill(chunk, i);
        assert(reply[0] == CHUNK && !reply[1] && !memcmp(reply + 2, chunk, CHUNK));
    }
    assert(position() == IMAGE);

    static const uint8_t record[RECORD_SIZE] = {0xa5, 0xa5, 0xa5, 0xa5, 1, 2, 3, 4, 5, 6, 7, 8};
    send(3, record, sizeof record);
    memset(flash_expected(RECORD), 0xff, PAGE);
    memcpy(flash_expected(RECORD), record, sizeof record);
    flash_check(" unlock erase:8004000 program:6 lock");
    assert(!memcmp(get(3), record, sizeof record));
    assert(position() == IMAGE);

    /* The controller restarts once the host has the status packet. */
    uint8_t restart[REPORT] = {5};
    assert(setup(CLASS_OUT, SET_REPORT, 0x305, 0, REPORT) && out(restart, REPORT));
    assert(!restarts);
    assert(finish() && restarts == 1);
    flash_check("");
    puts("A whole update passed");
}

/* No report names a slot. The offset alone could lead out of the spare one. */
static void check_positions(void)
{
    static const uint32_t outside[] = {
        SLOT_SIZE - CHUNK + 2, SLOT_SIZE,          SLOT_SIZE + 2,          0x80000000,
        0x08005000u - SLOT,    0x08004000u - SLOT, UINT32_MAX - CHUNK + 1, UINT32_MAX - 1,
    };
    uint8_t chunk[CHUNK];
    fill(chunk, 77);
    for (unsigned i = 0; i < ARRAY_SIZE(outside); ++i) {
        send_position(outside[i]);
        send_chunk(CHUNK, chunk);
        send_erase(PAGE);
        const uint8_t *reply = get(2);
        assert(!reply[0] && !reply[1]);
        assert(position() == outside[i]);
        flash_check("");
    }
    send_position(0);
    send_erase(SLOT_SIZE + 1);
    send_erase(UINT32_MAX);
    flash_check("");

    /* The last chunk of the slot. The one after it finds no room. */
    send_position(SLOT_SIZE - CHUNK);
    send_chunk(CHUNK, chunk);
    memcpy(flash_expected(SLOT + SLOT_SIZE - CHUNK), chunk, CHUNK);
    flash_check(" unlock ready program:30 lock");
    send_chunk(CHUNK, chunk);
    flash_check("");
    assert(position() == SLOT_SIZE);
    puts("Positions outside the spare slot passed");
}

static void check_chunk_sizes(void)
{
    static const uint16_t large[] = {CHUNK + 1, CHUNK_SIZE, 0x100, 0x8000, 0xffff};
    uint8_t chunk[CHUNK];
    fill(chunk, 99);
    send_position(0x100);
    for (unsigned i = 0; i < ARRAY_SIZE(large); ++i)
        send_chunk(large[i], chunk);
    flash_check("");
    send_chunk(0, chunk);
    flash_check(" unlock ready lock");
    assert(position() == 0x100);
    send_chunk(2, chunk);
    memcpy(flash_expected(SLOT + 0x100), chunk, 2);
    flash_check(" unlock ready program:1 lock");
    assert(position() == 0x102);

    /* An odd size is for the end of an image. The offset after it is odd, and
     * nothing is written there until the host sets another. */
    send_chunk(CHUNK - 1, chunk);
    memcpy(flash_expected(SLOT + 0x102), chunk, CHUNK);
    flash_check(" unlock ready program:30 lock");
    assert(position() == 0x102 + CHUNK - 1);
    send_chunk(CHUNK, chunk);
    send_chunk(1, chunk);
    flash_check("");
    assert(position() == 0x102 + CHUNK - 1);
    send_position(0x102);

    /* Sent again without a new position, a chunk goes after the first one. */
    for (unsigned i = 0; i < 2; ++i) {
        send_chunk(CHUNK, chunk);
        memcpy(flash_expected(SLOT + 0x102 + i * CHUNK), chunk, CHUNK);
        flash_check(" unlock ready program:30 lock");
    }
    /* With one, it goes to the same place. */
    send_position(0x102);
    send_chunk(CHUNK, chunk);
    flash_check(" unlock ready program:30 lock");
    assert(position() == 0x102 + CHUNK);

    /* A chunk that the flash did not take leaves the position where it was. */
    flash_fail_after(3);
    fill(chunk, 11);
    send_chunk(CHUNK, chunk);
    memcpy(flash_expected(SLOT + 0x102 + CHUNK), chunk, 6);
    flash_check(" unlock ready program:3 lock");
    assert(position() == 0x102 + CHUNK);
    puts("Chunk sizes, repeats and timeouts passed");
}

/* A report whose first byte is not the ID that the SETUP named is refused
 * before its status stage, whatever the buffer holds from the report before. */
static void check_identity(void)
{
    static const uint16_t lengths[] = {PACKET - 1, PACKET, 100, 2 * PACKET};
    uint8_t chunk[CHUNK], report[2 * PACKET] = {0};
    fill(chunk, 2);
    send_position(0x300);
    send_chunk(CHUNK, chunk);
    memcpy(flash_expected(SLOT + 0x300), chunk, CHUNK);
    flash_check(" unlock ready program:30 lock");

    for (unsigned id = 1; id <= 5; ++id) {
        for (unsigned sent = 0; sent < 256; ++sent) {
            uint16_t length = lengths[sent % ARRAY_SIZE(lengths)];
            if (sent == id)
                continue;
            report[0] = sent;
            assert(!send_as(id, report, length) && stalled());
            /* The host may poll again. Nothing is left to carry out. */
            complete(EP_TX_DONE);
            flash_check("");
        }
    }
    /* Long enough for the restart that the SETUP names, too short for the chunk
     * that the data are. */
    static const uint8_t crossed[] = {2, 4, 0, 0, 0};
    assert(!send_as(5, crossed, sizeof crossed));
    flash_check("");
    assert(position() == 0x300 + CHUNK);
    puts("Reports under another ID passed");
}

/* Reports carry each step out by itself. The order is up to the flasher. */
static void check_order(void)
{
    static const uint8_t record[RECORD_SIZE] = {1, 2, 3};
    uint8_t chunk[CHUNK];
    fill(chunk, 55);
    send(3, record, sizeof record);
    memset(flash_expected(RECORD), 0xff, PAGE);
    memcpy(flash_expected(RECORD), record, sizeof record);
    flash_check(" unlock erase:8004000 program:6 lock");
    send_position(PAGE);
    send_chunk(CHUNK, chunk);
    memcpy(flash_expected(SLOT + PAGE), chunk, CHUNK);
    flash_check(" unlock ready program:30 lock");
    /* The erase starts at the page of the position, and that one is past the chunk. */
    send_erase(1);
    memset(flash_expected(SLOT + PAGE), 0xff, PAGE);
    flash_check(" unlock erase:8041000 lock");
    assert(position() == PAGE + CHUNK);
    puts("Reports out of order passed");
}

/* A report that the host gives up before its status packet is not carried
 * out, and the next report starts from its own SETUP. */
static void check_cut_off(void)
{
    uint8_t chunk[CHUNK], report[2 * PACKET] = {1, 0x40};
    fill(chunk, 33);
    send_position(0x20);
    assert(setup(CLASS_OUT, SET_REPORT, 0x301, 0, REPORT));
    assert(position() == 0x20);
    assert(setup(CLASS_OUT, SET_REPORT, 0x301, 0, 128) && out(report, PACKET));
    assert(position() == 0x20);
    assert(setup(CLASS_OUT, SET_REPORT, 0x301, 0, REPORT) && out(report, REPORT));
    assert(position() == 0x20);
    /* The one cut off asked for two packets, this one brings a single one. */
    assert(setup(CLASS_OUT, SET_REPORT, 0x301, 0, 128) && out(report, PACKET));
    send_position(0x30);
    assert(position() == 0x30);
    /* A second status packet does not carry a report out again. */
    send_position(0x200);
    send_chunk(CHUNK, chunk);
    memcpy(flash_expected(SLOT + 0x200), chunk, CHUNK);
    flash_check(" unlock ready program:30 lock");
    complete(EP_TX_DONE);
    flash_check("");
    assert(position() == 0x200 + CHUNK);

    /* The status packet of a later request does not carry out the report that
     * was cut off, on what the buffer holds from the one before: neither
     * right away nor after a reset of the bus. */
    static const uint16_t cut[] = {0, REPORT};
    for (unsigned i = 0; i < 2 * ARRAY_SIZE(cut); ++i) {
        assert(setup(CLASS_OUT, SET_REPORT, 0x302, 0, REPORT));
        memcpy(report, (uint8_t[]){2, CHUNK, 0}, 3);
        assert(!cut[i / 2] || out(report, cut[i / 2]));
        if (i & 1)
            bus_reset();
        assert(command(TO_DEVICE, USB_SET_ADDRESS, 5, 0));
        flash_check("");
        assert(position() == 0x200 + CHUNK);
    }
    /* A reset alone drops it too. No packet can follow one without a SETUP,
     * so the packet here is one that the controller had already taken. */
    assert(setup(CLASS_OUT, SET_REPORT, 0x302, 0, REPORT) && out(report, REPORT));
    bus_reset();
    complete(EP_TX_DONE);
    flash_check("");
    assert(position() == 0x200 + CHUNK);
    bus_reset();
    puts("Reports cut off passed");
}

/* The defects below are known and left alone. Each comment says why. */

/* The bytes that did not come are the ones a packet before left in the packet
 * memory. No host sends less than it announced. Refusing such a packet would
 * make every report depend on the packet count that the controller writes,
 * which the loader has never read and which has not been seen on hardware. */
static void short_data_packet(void)
{
    uint8_t report[REPORT] = {1, 0x40};
    send_position(0x20);
    assert(setup(CLASS_OUT, SET_REPORT, 0x301, 0, REPORT));
    assert(out(report, 2));
    finish();
    assert(position() == 0x20);
}

/* Nothing puts the ID in front of a response, so it is the last sent one. The
 * factory loader answers that way, and docs/protocol.md tells the host. */
static void id_of_response(void)
{
    uint8_t report[REPORT];
    send_position(0);
    assert(control_read(CLASS_IN, GET_REPORT, 0x303, 0, REPORT, report) == REPORT);
    assert(report[0] == 3);
}

int main(void)
{
    board_start();
    usb_init();
    bus_reset();
    check_first_report();
    check_address();
    check_configuration();
    check_unsupported();
    check_response_sizes();
    check_deferred();
    check_descriptors();
    check_report_lengths();
    check_update();
    check_positions();
    check_chunk_sizes();
    check_order();
    check_identity();
    check_cut_off();
    expected_failure("a short data packet is taken as a whole one", short_data_packet);
    expected_failure("a response carries the ID of another report", id_of_response);
    return 0;
}
