#ifndef F5_SETTINGS_H
#define F5_SETTINGS_H
#include <stddef.h>
#include "platform.h"

typedef enum { MODE_USB, MODE_RADIO, MODE_EMI } ControllerMode;
typedef enum { COUNTS_OFF, COUNTS_RUNNING, COUNTS_SEND_RESET, COUNTS_RESTART } ControllerCountState;

/* Startup sets bytes 0..2 to 0, 1, 3 and clears byte 9.
 * No reads of this prefix have been identified. */
typedef struct {
    u8 initial[10];
    ControllerMode mode;
    u8 forget_peer, notify, output_repeats, channel_stats;
    ControllerCountState packet_counts;
} AppConfig;
STATIC_ASSERT(app_config_size, sizeof(AppConfig) == 16 && offsetof(AppConfig, mode) == 10 &&
                                   offsetof(AppConfig, packet_counts) == 15);

/* Offsets in the 20-byte flash record read at SETTINGS_BASE. */
typedef struct {
    u32 id;
    u8 reserved_4[5], tx_power, pair_power, reserved_11[2];
    u8 xtal_cap, reserved_14[6];
} TxSettings;
STATIC_ASSERT(tx_settings_size, sizeof(TxSettings) == 20 && offsetof(TxSettings, id) == 0 &&
                                    offsetof(TxSettings, tx_power) == 9 &&
                                    offsetof(TxSettings, pair_power) == 10 &&
                                    offsetof(TxSettings, xtal_cap) == 13);

extern AppConfig app_config;
extern TxSettings tx_settings;
extern u32 paired_receiver_id, flash_peer_offset;

void load_settings(void);
int save_receiver_id(void);
int clear_receiver_id(void);

#endif
