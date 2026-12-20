#include "command.h"
#include "output.h"
#include "storage/records.h"
#include "system/settings.h"
#include "system/power.h"
#include <string.h>

static void save(const GlobalConfig *config)
{
    update_record(KEY_GLOBAL, config, sizeof(*config), 10000);
}

static int change_setting(uint8_t key, const uint8_t *data, uint8_t size)
{
    if (!size)
        return -1;
    GlobalConfig config = settings()->global;
    switch (key) {
        case 0x01:
            if (size > sizeof(config.name))
                return -1;
            memset(config.name, 0, sizeof(config.name));
            memcpy(config.name, data, size);
            save(&config);
            return 0;
        case 0x14:
            if (size != 1)
                return -1;
            config.quick_switch = data[0] != 0;
            save(&config);
            return 0;
        case 0x17:
            if (size != 1)
                return -1;
            config.local_mapping = data[0] != 0;
            save(&config);
            return 0;
        case 0x19:
            if (size != 1)
                return -1;
            config.auto_center = data[0] != 0;
            save(&config);
            return 0;
        case 0x20:
            if (size != 1)
                return -1;
            config.sleep_minutes = data[0];
            save(&config);
            request_sleep_update();
            return 0;
        case 0x21:
            if (size != 2)
                return -1;
            config.report_hz = data[0] | data[1] << 8;
            save(&config);
            return 0;
        case 0x22:
            if (size != 1 || data[0] < 8 || data[0] > 12)
                return -1;
            config.stick_bits = data[0];
            save(&config);
            return 0;
        case 0x25: {
            if (size != 1)
                return -1;
            uint8_t enabled = config.third_party;
            if (!data[0]) {
                config.third_party = 0;
                if (enabled)
                    revoke_control();
            } else {
                config.third_party = 1;
            }
            save(&config);
            return 0;
        }
        case 0x26:
            if (size != 1)
                return -1;
            config.xinput_home = data[0] != 0;
            save(&config);
            return 0;
        default:
            return -1;
    }
}

static int set_options(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return reply_status(CMD_OPTIONS, REPLY_BAD_LENGTH, reply);
    uint8_t key = data[0];
    /* A refusal of any kind is reported as a bad length. */
    if (change_setting(key, data + 1, size - 1))
        return reply_status(CMD_OPTIONS, REPLY_BAD_LENGTH, reply);
    uint8_t result[2] = {REPLY_OK, key};
    return reply_data(CMD_OPTIONS, result, sizeof(result), reply);
}

void register_settings_commands(void)
{
    register_command(CMD_OPTIONS, set_options);
}
