#include "storage/sleep.h"
#include <easyflash.h>
#include <stdbool.h>
#include <stm32f10x_bkp.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

static const char sleep_key[] = "sleep_state";

enum { SLEEP_SIGNATURE = 0xf5a5, WAKE_ONCE = 2, LAST_STATE = 5 };

/* MH2113 backup registers DR41 and DR42 hold a signature and a state. */
#define BACKUP_SIGNATURE (*(volatile uint32_t *)(BKP_BASE + BKP_DR41))
#define BACKUP_STATE     (*(volatile uint32_t *)(BKP_BASE + BKP_DR42))

static void access_backup(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_BKP | RCC_APB1Periph_PWR, ENABLE);
    PWR_BackupAccessCmd(ENABLE);
}

/* Reads the state the backup registers hold. False, and state is left alone,
 * when they do not carry the signature or the value is not a state. */
static bool backup_state(uint8_t *state)
{
    access_backup();
    uint16_t signature = BACKUP_SIGNATURE;
    uint16_t value = BACKUP_STATE;
    if (signature != SLEEP_SIGNATURE || value > LAST_STATE)
        return false;
    *state = (uint8_t)value;
    return true;
}

uint8_t load_sleep_state(uint8_t *state)
{
    uint32_t value = 0;
    if (!state)
        return 0;
    if (backup_state(state))
        return 1;
    if (ef_get_env_blob(sleep_key, &value, sizeof(value), NULL) != sizeof(value)) {
        *state = 0;
        return 0;
    }
    if (value > LAST_STATE)
        value = 0;
    if (value == WAKE_ONCE)
        value = 0;
    *state = value;
    return 1;
}

/* False when state is not one the registers can hold. */
static bool write_backup(uint8_t state)
{
    if (state > LAST_STATE)
        return false;
    access_backup();
    if (state) {
        BACKUP_STATE = state;
        BACKUP_SIGNATURE = SLEEP_SIGNATURE;
    } else {
        BACKUP_STATE = 0;
        BACKUP_SIGNATURE = 0;
    }
    return true;
}

uint8_t save_sleep_state(uint8_t state)
{
    /* A one-shot wake must not survive a loss of backup power. */
    uint32_t value = state == WAKE_ONCE ? 0 : state;
    bool saved = write_backup(state);
    return ef_set_env_blob(sleep_key, &value, sizeof(value)) == EF_NO_ERR ? 1 : saved;
}

uint8_t consume_wake_flag(void)
{
    uint8_t state;
    if (!backup_state(&state))
        return 0;
    if (state == WAKE_ONCE) {
        write_backup(0);
        return 1;
    }
    return 0;
}

void clear_sleep_state(void)
{
    uint32_t value = 0;
    write_backup(0);
    ef_set_env_blob(sleep_key, &value, sizeof(value));
}
