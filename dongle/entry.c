/* Boot settings, device identity and pairing. */
#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "storage.h"
#include "calibration.h"
#include "sdk_version.h"

#if PACKAGE_TYPE != FLASH_PACKAGE
#error "Select FLASH_PACKAGE in the B80 SDK calibration.h for the Vader 5 Pro"
#endif

const char version_strings[] _attribute_session_(".sdk_version") =
    SDK_VERSION(B80_S2_V1.5.0) "app_sdk_V2.1.1$$$";

void fill_random(int n, u8 *dst)
{
    int i = 0;
    u32 value = 0;
    for (; i < n; i++) {
        if (!(i & 3))
            value = rand();
        dst[i] = value;
        value >>= 8;
    }
}

ReceiverConfig receiver_config;
DeviceInfo device_info = {.signature = 0x01020304};
u8 link_code = RF_SYNC;
u16 hold_ticks = 2000;
u8 hop_channels[CHANNEL_COUNT] = DEFAULT_HOPS;

int main(void)
{
    blc_pm_select_internal_32k_crystal();
    cpu_wakeup_init(EXTERNAL_XTAL_24M);
    wd_32k_stop();
    user_read_flash_value_calib();
    clock_init(SYS_CLK_48M_Crystal);
    gpio_init(1);
    receiver_config.initial[0] = 0;
    receiver_config.initial[2] = 3;
    receiver_config.initial[1] = 1;
    receiver_config.channel_stats = 0;
    receiver_config.report_stats = 0;
    receiver_config.packet_counts = PACKET_COUNTS_OFF;
    receiver_config.test_enabled = 0;
    random_generator_init();
    read_image_crc();
    init_receiver();
    init_io_receiver();
    init_queues();
    wd_set_interval_ms(800, SYSTEM_CLOCK_HZ / 1000);
    wd_start();
    for (;;) {
        wd_clear();
        receiver_cycle();
    }
}

int check_id(const u8 *request)
{
    u8 id[16] = {0};
    memcpy(id, request + offsetof(PairPacket, controller_token), sizeof last_id);
    if (!memcmp(&last_id, id, sizeof last_id))
        pair_state = 1;
    else
        memcpy(&last_id, id, sizeof last_id);
    return 1;
}
