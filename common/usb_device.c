/* Bring up the composite USB device on both B80 boards. */
#include "driver.h"
#include "app.h"

void setup_usb(void)
{
    init_usb_fifo();
    store_callback(usb_callback);
    reg_usb_ep_en = BIT(EP_XINPUT) | BIT(EP_DESKTOP) | BIT(EP_CONTROLLER) | BIT(EP_VENDOR) |
                    BIT(EP_XINPUT_OUT) | BIT(EP_CONTROLLER_OUT);
    reset_usb_queue();
    gpio_set_func(GPIO_DP, DP);
    gpio_set_func(GPIO_DM, DM);
    gpio_set_input_en(GPIO_DP | GPIO_DM, 1);
    usb_dp_pullup_en(1);
    init_input_state();
#ifdef F5_CONTROLLER
    clear_pending();
#endif
}
