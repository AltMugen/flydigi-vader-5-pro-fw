/* Switch back to listening on the current hop. */
#include "driver.h"
#include "radio.h"
#include "receiver.h"

volatile u8 last_channel = 0;
volatile u32 tx_power_timer = 0;

_attribute_ram_code_sec_ void listen(void)
{
    int changed = last_channel != channel_index;
    if (changed)
        reg_gpio_pd_out ^= BIT(3);
    phase = TX_WAIT_REPLY;
    if (changed)
        reg_gpio_pb_out |= BIT(2);
    rf_set_tx_rx_off();
    power_change();
    radio_power();
    tune(channel_index, 0x8000);
    rf_set_rxmode();
    if (changed)
        reg_gpio_pb_out &= ~BIT(2);
    last_channel = channel_index;
}
