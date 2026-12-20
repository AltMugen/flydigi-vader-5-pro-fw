#include "storage/sleep.h"
#include <easyflash.h>
#include <stdint.h>
#include <stm32f10x_bkp.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

static const char sleep_key[] = "sleep_state";

enum { SLEEP_SIGNATURE = 0xf5a5 };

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
static bool backup_state(SavedSleep *state)
{
    access_backup();
    uint16_t signature = BACKUP_SIGNATURE;
    uint16_t value = BACKUP_STATE;
    if (signature != SLEEP_SIGNATURE || value > SAVED_QUICK)
        return false;
    *state = (SavedSleep)value;
    return true;
}

bool load_sleep_state(SavedSleep *state)
{
    uint32_t value = 0;
    if (!state)
        return false;
    if (backup_state(state))
        return true;
    if (ef_get_env_blob(sleep_key, &value, sizeof(value), NULL) != sizeof(value)) {
        *state = SAVED_NOTHING;
        return false;
    }
    if (value > SAVED_QUICK)
        value = SAVED_NOTHING;
    if (value == SAVED_WAKE)
        value = SAVED_NOTHING;
    *state = (SavedSleep)value;
    return true;
}

/* False when state is not one the registers can hold. */
static bool write_backup(SavedSleep state)
{
    if (state > SAVED_QUICK)
        return false;
    access_backup();
    if (state != SAVED_NOTHING) {
        BACKUP_STATE = state;
        BACKUP_SIGNATURE = SLEEP_SIGNATURE;
    } else {
        BACKUP_STATE = 0;
        BACKUP_SIGNATURE = 0;
    }
    return true;
}

bool save_sleep_state(SavedSleep state)
{
    /* A one-shot wake must not survive a loss of backup power. */
    uint32_t value = state == SAVED_WAKE ? SAVED_NOTHING : state;
    bool saved = write_backup(state);
    return ef_set_env_blob(sleep_key, &value, sizeof(value)) == EF_NO_ERR || saved;
}

bool consume_wake_flag(void)
{
    SavedSleep state;
    if (!backup_state(&state))
        return false;
    if (state == SAVED_WAKE) {
        write_backup(SAVED_NOTHING);
        return true;
    }
    return false;
}

void clear_sleep_state(void)
{
    uint32_t value = SAVED_NOTHING;
    write_backup(SAVED_NOTHING);
    ef_set_env_blob(sleep_key, &value, sizeof(value));
}
