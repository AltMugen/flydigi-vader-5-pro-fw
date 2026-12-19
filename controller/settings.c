/* Read the controller identity, radio power and calibration settings. */
#include "driver.h"
#include "settings.h"
#include "storage.h"

TxSettings tx_settings;

AppConfig app_config;

void load_settings(void)
{
    u8 *record = (u8 *)&tx_settings;
    flash_read_page(SETTINGS_BASE, sizeof tx_settings, record);
    if (tx_settings.id == FLASH_ERASED_WORD)
        generate_device_id(record);
    if (tx_settings.pair_power == FLASH_ERASED_BYTE)
        tx_settings.pair_power = RF_POWER_P3p95dBm;
    if (tx_settings.tx_power == FLASH_ERASED_BYTE)
        tx_settings.tx_power = RF_POWER_P8p99dBm;
    if (tx_settings.xtal_cap != FLASH_ERASED_BYTE)
        rf_update_internal_cap(tx_settings.xtal_cap);
}
