#include "driver.h"
#include "receiver.h"

_attribute_ram_code_sec_ void start_response(int length)
{
    phase = TX_SENDING;
    reg_gpio_pd_out |= BIT(2);
    response.dma_length = length + 1;
    response.length = length;
    reg_rf_ll_ctrl_2 = 0xf0;
    rf_set_tx_rx_off();
    rf_start_stx(&response, clock_time());
}
