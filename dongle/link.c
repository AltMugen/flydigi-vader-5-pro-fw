#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "radio.h"

volatile int idle_time_ms;
static u32 last_tick;
u8 link_established;
static u8 alternate;

void tick_connected(void)
{
    commit_response();
    /* While transmitting, tx_done will resume listening. */
    int transmitting = phase == TX_SENDING;
    channel_index = next_hop(hop_option, channel_index);
    if (!transmitting)
        listen();
}

void service_radio(void)
{
    power_tick();
    if (clock_time_exceed(last_tick, 1000)) {
        last_tick = clock_time();
        ++idle_time_ms;
        if (idle_time_ms > 18) {
            if (!pairing) {
                idle_time_ms = 14;
                use_access_code(receiver_id, DATA_ACCESS_TAG);
            } else {
                idle_time_ms = 17;
                if (alternate) {
                    alternate = 0;
                    use_access_code(pairing_access_code, PAIR_ACCESS_TAG);
                } else {
                    alternate = 1;
                    use_access_code(receiver_id, DATA_ACCESS_TAG);
                }
                rf_set_tx_rx_off();
                if (power_ctrl_state == 2) {
                    power_ctrl_state = 1;
                    radio_power();
                    start_response(1);
                } else {
                    power_ctrl_state = 1;
                    radio_power();
                    tune(channel_index);
                    rf_set_rxmode();
                }
            }
        }
    }
}
