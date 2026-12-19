/* Controller identification during pairing. */
#include "driver.h"
#include "radio.h"
#include "pairing.h"
#include "storage.h"

enum {
    /* Pairing requests are accepted this long after the first check. */
    PAIRING_WINDOW_US = 100 * 1000,
    /* A controller must be this close. The stored threshold lowers the level. */
    PAIR_RSSI_BASE = 46,
    /* Larger jumps between two requests do not enter the average. */
    PAIR_RSSI_MAX_STEP = 16,
    /* Requests in a row from one controller before the receiver answers. */
    PAIR_CONFIRMATIONS = 2
};

/* The first four bytes of the 20-byte settings record hold the receiver ID. */
typedef struct {
    u32 id;
    u16 reserved_4, pair_code;
    u8 reserved_8[4], rssi_threshold, reserved_13[4];
    u8 direct_id, reserved_18[2];
} ReceiverSettings;
STATIC_ASSERT(receiver_settings_layout, sizeof(ReceiverSettings) == 20 &&
                                            offsetof(ReceiverSettings, id) == 0 &&
                                            offsetof(ReceiverSettings, pair_code) == 6 &&
                                            offsetof(ReceiverSettings, rssi_threshold) == 12 &&
                                            offsetof(ReceiverSettings, direct_id) == 17);

static ReceiverSettings settings;
volatile u32 receiver_id;
u32 pairing_access_code = DEFAULT_PAIR_ID;
u8 pairing = 1;
static u8 pair_state;
static u8 confirmations, recent_pair_rssi;
u32 peer;
static u32 last_id, pairing_started, smoothed_rssi;
int (*pair_callback)(const PairPacket *);

static int check_id(const PairPacket *request)
{
    if (last_id == request->controller_token)
        pair_state = 1;
    else
        last_id = request->controller_token;
    return 1;
}

void expire_pairing(void)
{
    if (!pairing_started)
        pairing_started = clock_time() | 1;
    else if (pairing && clock_time_exceed(pairing_started, PAIRING_WINDOW_US)) {
        pairing = 0;
        pair_state = 0;
    }
}

int accept_pair(const RxSlot *rx)
{
    u8 level = RF_TPLL_PACKET_RSSI_GET(rx->dma);
    if (!smoothed_rssi)
        smoothed_rssi = level;
    int delta = recent_pair_rssi - level;
    if ((delta < 0 ? -delta : delta) <= PAIR_RSSI_MAX_STEP)
        smoothed_rssi = (smoothed_rssi * 2 + level) / 3;
    recent_pair_rssi = level;
    if (smoothed_rssi > (unsigned)(PAIR_RSSI_BASE - settings.rssi_threshold)) {
        const PairPacket *request = &rx->pairing;
        if (peer && peer == request->controller_token) {
            ++confirmations;
        } else {
            if (!peer)
                peer = request->controller_token;
            confirmations = 0;
            pair_state = 0;
        }
        if (confirmations >= PAIR_CONFIRMATIONS) {
            response.type = RF_KIND_PAIR;
            u32 id = receiver_id;
            for (int i = 0; i < 4; ++i)
                response.payload[i] = id >> (8 * i);
            for (int i = 0; i < 4; ++i)
                response.payload[i + 4] = peer >> (8 * i);
            response.length = PAIR_RADIO_LENGTH;
            response.dma_length = PAIR_DMA_LENGTH;
            if (pair_state)
                start_response(PAIR_RADIO_LENGTH);
            pair_callback = check_id;
            return 1;
        }
    }
    return 0;
}

/* Reflected CRC-16 (polynomial 0x1021) over the ID in flash byte order. */
static inline u16 address_crc(const u8 *p, int n)
{
    u16 crc = 0xffff;
    while (n--) {
        unsigned v = *p++;
        for (int j = 0; j < 8; ++j) {
            unsigned bit = (crc ^ v) & 1;
            crc >>= 1;
            if (bit)
                crc ^= 0x8408;
            v >>= 1;
        }
    }
    return crc;
}

void init_receiver(void)
{
    u8 *record = (u8 *)&settings;
    flash_read_page(SETTINGS_BASE, sizeof settings, record);
    if (settings.id == FLASH_ERASED_WORD) {
        generate_device_id(record);
        settings.direct_id = 0;
    }
    if (settings.direct_id == 1)
        receiver_id = settings.id;
    else {
        /* Encode each pair of CRC bits followed by its complement. */
        u16 crc = address_crc(record, sizeof settings.id);
        u32 code = 0;
        for (int i = 0; i < 16; i += 2) {
            u8 bits = (crc >> i) & 3;
            code = (code << 4) | ((bits << 2) | (~bits & 3));
        }
        receiver_id = code;
    }
    /* Pairing encodes one bit at a time, least significant bit first. */
    if (settings.pair_code != 0xffff) {
        pairing_access_code = 0;
        for (u8 i = 0; i < 16; ++i) {
            u8 bit = (settings.pair_code >> i) & 1;
            pairing_access_code = (pairing_access_code << 2) | (bit ? 1 : 2);
        }
    }
    if (settings.rssi_threshold == FLASH_ERASED_BYTE)
        settings.rssi_threshold = 0;
}
