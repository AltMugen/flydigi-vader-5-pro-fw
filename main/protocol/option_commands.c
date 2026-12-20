#include "protocol/command.h"
#include "base/util.h"
#include "protocol/output.h"
#include "storage/records.h"
#include "system/settings.h"
#include "system/reboot.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

static void save(const GlobalConfig *config)
{
    update_record(KEY_GLOBAL, config, sizeof(*config), 10000);
}

/* How the payload of an option becomes its field. */
typedef enum {
    OPTION_FLAG, /* one byte; anything but zero is stored as 1 */
    OPTION_VALUE /* stored as sent: the wire and the record are both little-endian */
} OptionKind;

typedef struct {
    uint8_t key;    /* OptionKey */
    uint8_t offset; /* of the field in GlobalConfig */
    uint8_t size;   /* of the field, and of the payload that sets it */
    uint8_t kind;   /* OptionKind */
} Option;

#define OPTION(key, field, kind)                                                                   \
    {key, offsetof(GlobalConfig, field), sizeof(((GlobalConfig *)0)->field), kind}

/* OPTION_NAME is not here: it is the one option of variable length. */
static const Option options[] = {
    OPTION(OPTION_QUICK_SWITCH, quick_switch, OPTION_FLAG),
    OPTION(OPTION_LOCAL_MAPPING, local_mapping, OPTION_FLAG),
    OPTION(OPTION_AUTO_CENTER, auto_center, OPTION_FLAG),
    OPTION(OPTION_SLEEP_MINUTES, sleep_minutes, OPTION_VALUE),
    OPTION(OPTION_REPORT_HZ, report_hz, OPTION_VALUE),
    OPTION(OPTION_STICK_BITS, stick_bits, OPTION_VALUE),
    OPTION(OPTION_THIRD_PARTY, third_party, OPTION_FLAG),
    OPTION(OPTION_XINPUT_HOME, xinput_home, OPTION_FLAG),
};

/* The stick resolutions the host may ask for. */
enum { STICK_BITS_MIN = 8, STICK_BITS_MAX = 12 };

static const Option *find_option(uint8_t key)
{
    for (unsigned i = 0; i < ARRAY_SIZE(options); ++i) {
        if (options[i].key == key)
            return &options[i];
    }
    return NULL;
}

static bool change_name(GlobalConfig *config, const uint8_t *data, uint8_t size)
{
    if (size > sizeof(config->name))
        return false;
    memset(config->name, 0, sizeof(config->name));
    memcpy(config->name, data, size);
    save(config);
    return true;
}

static bool change_setting(uint8_t key, const uint8_t *data, uint8_t size)
{
    if (!size)
        return false;
    GlobalConfig config = settings()->global;
    if (key == OPTION_NAME)
        return change_name(&config, data, size);

    const Option *option = find_option(key);
    if (!option || size != option->size)
        return false;
    if (key == OPTION_STICK_BITS && (data[0] < STICK_BITS_MIN || data[0] > STICK_BITS_MAX))
        return false;
    /* A program that drives the outputs loses them as soon as the permission
     * is taken away, before the record is saved. */
    if (key == OPTION_THIRD_PARTY && config.third_party && !data[0])
        revoke_control();

    uint8_t *field = (uint8_t *)&config + option->offset;
    if (option->kind == OPTION_FLAG)
        *field = data[0] != 0;
    else
        memcpy(field, data, option->size);
    save(&config);
    if (key == OPTION_SLEEP_MINUTES)
        request_sleep_update();
    return true;
}

static int set_options(uint8_t cmd, const uint8_t *data, uint8_t size, uint8_t *reply)
{
    if (!size)
        return reply_status(CMD_OPTIONS, REPLY_BAD_LENGTH, reply);
    uint8_t key = data[0];
    /* A refusal of any kind is reported as a bad length. */
    if (!change_setting(key, data + 1, size - 1))
        return reply_status(CMD_OPTIONS, REPLY_BAD_LENGTH, reply);
    uint8_t result[2] = {REPLY_OK, key};
    return reply_data(CMD_OPTIONS, result, sizeof(result), reply);
}

void register_settings_commands(void)
{
    register_command(CMD_OPTIONS, set_options);
}
