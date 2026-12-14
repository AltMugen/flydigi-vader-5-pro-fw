#ifndef F5_SETTINGS_H
#define F5_SETTINGS_H
#include <stddef.h>
#include "platform.h"

/* Only startup writes to the first ten bytes. */
typedef struct {
    u8 initial[10];
    u8 mode, forget_peer, notify, output_repeats, channel_stats, packet_counts;
} AppConfig;
STATIC_ASSERT(app_config_size, sizeof(AppConfig) == 16 && offsetof(AppConfig, mode) == 10);

/* The RF chip reads 20 bytes from the factory settings page. */
typedef union {
    u8 bytes[20];
    struct {
        u32 id;
        u8 reserved[5], tx_power, pair_power, option_11;
        u8 reserved_12, cap, reserved_14, link_option;
    };
} TxSettings;
STATIC_ASSERT(tx_settings_size,
              sizeof(TxSettings) == 20 && offsetof(TxSettings, link_option) == 15);

/* The vendor info reply returns the signature first and the image CRC second. */
typedef struct {
    u32 image_crc, signature;
} DeviceInfo;
STATIC_ASSERT(device_info_size, sizeof(DeviceInfo) == 8);

/* The stored length covers only the four token bytes. */
typedef struct {
    u8 length, reserved[2], token[4], unused[52];
} LinkSettings;

typedef struct {
    u8 options[9];
    LinkSettings link;
} LinkConfig;
STATIC_ASSERT(link_config_size, sizeof(LinkConfig) == 68);

extern AppConfig app_config;
extern TxSettings tx_settings;
extern DeviceInfo device_info;
extern LinkConfig link_options;
extern LinkSettings *link_settings;

#endif
