#ifndef F5_SETTINGS_H
#define F5_SETTINGS_H
#include <stddef.h>
#include "platform.h"

/* Startup sets bytes 0..2 to 0, 1, 3 and clears byte 9.
 * No reads of this prefix have been identified. */
typedef struct {
    u8 initial[10];
    u8 mode, forget_peer, notify, output_repeats, channel_stats, packet_counts;
} AppConfig;
STATIC_ASSERT(app_config_size, sizeof(AppConfig) == 16 && offsetof(AppConfig, mode) == 10);

/* Offsets in the 20-byte flash record read at SETTINGS_BASE. */
typedef union {
    u8 bytes[20];
    struct {
        u32 id;
        u8 reserved_4[5], tx_power, pair_power, option_11;
        u8 reserved_12, xtal_cap, reserved_14, link_option;
        u8 reserved_16[4];
    };
} TxSettings;
STATIC_ASSERT(tx_settings_size, sizeof(TxSettings) == 20 && offsetof(TxSettings, tx_power) == 9 &&
                                    offsetof(TxSettings, pair_power) == 10 &&
                                    offsetof(TxSettings, xtal_cap) == 13 &&
                                    offsetof(TxSettings, link_option) == 15);

/* The vendor info reply returns the signature first and the image CRC second. */
typedef struct {
    u32 image_crc, signature;
} DeviceInfo;
STATIC_ASSERT(device_info_size, sizeof(DeviceInfo) == 8);

enum { DEFAULT_LINK_OPTION = 8 };
b
/* F5 keeps a second copy of the pairing token. The header matches the DMA and
 * radio length convention. Only pair_packet is submitted for pairing. */
typedef struct {
    u8 length, reserved[2], token[4];
} LinkToken;

typedef struct {
    u32 dma_length;
    u8 radio_length;
    LinkToken payload;
    u8 reserved[52];
} LinkFrame;
STATIC_ASSERT(link_frame_size, sizeof(LinkFrame) == 64 && offsetof(LinkFrame, payload) == 5 &&
                                   offsetof(LinkToken, token) == 3);

extern AppConfig app_config;
extern TxSettings tx_settings;
extern DeviceInfo device_info;
extern u8 radio_link_option;
extern LinkFrame pairing_template;
extern LinkToken *link_token_copy;

#endif
