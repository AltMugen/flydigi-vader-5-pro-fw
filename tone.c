/* Single-carrier test mode for the B80 radio. */
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

void single_tone(u8 level, signed char channel)
{
    rf_set_channel_singletone(channel);
    RF_LL_CTRL0 = 0x45;
    rf_set_power_level_index_singletone(level);
}
