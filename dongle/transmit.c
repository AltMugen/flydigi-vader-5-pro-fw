#include "driver.h"
#include "receiver.h"

_attribute_ram_code_sec_ void start_response(int length)
{
    phase = 1;
    REG_ADDR8(0x51b) |= BIT(2);
    response.dma_length = length + 1;
    response.length = length;
    REG_ADDR8(0xf15) = 0xf0;
    rf_set_tx_rx_off();
    rf_start_stx(&response, clock_time());
}
