/* Read the controller identity, radio power and calibration settings. */
#include "driver.h"
#include "app.h"
#include "storage.h"

TxSettings tx_settings;
u8 radio_link_option = DEFAULT_LINK_OPTION;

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
    /* 0xa8 matches a B80 power code, but this build never passes byte 11 to the radio. */
    if (tx_settings.option_11 == FLASH_ERASED_BYTE)
        tx_settings.option_11 = 0xa8;
    if (tx_settings.link_option == FLASH_ERASED_BYTE)
        radio_link_option = DEFAULT_LINK_OPTION;
    else
        radio_link_option = tx_settings.link_option;
    if (tx_settings.xtal_cap != FLASH_ERASED_BYTE)
        rf_update_internal_cap(tx_settings.xtal_cap);
}
