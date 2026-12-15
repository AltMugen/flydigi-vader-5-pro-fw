#include "driver.h"
#include "receiver.h"

u16 link_events = 0;
u32 pairing_time = 0;
u8 last_request = 0;

u32 ota_offset = 0;
VendorTxPool usb_tx_pool = {{0}};
Queue usb_tx_queue = QUEUE_INIT(usb_tx_pool);

_attribute_ram_code_sec_ void start_response(int length)
{
    phase = TX_SENDING;
    reg_gpio_pd_out |= BIT(2);
    response.dma_length = length + 1;
    response.length = length;
    rf_set_tx_pipe(0);
    rf_set_tx_rx_off();
    rf_start_stx(&response, clock_time());
}
